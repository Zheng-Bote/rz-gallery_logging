/**
 * SPDX-FileComment: Centralized Event Logging Service for rz-gallery.
 * SPDX-FileType: SOURCE
 * SPDX-FileContributor: ZHENG Robert
 * SPDX-FileCopyrightText: 2026 ZHENG Robert
 * SPDX-License-Identifier: Apache-2.0
 *
 * @.cursor/rules/file-header.mdc backend/services/logging/main.cpp
 * @brief Service implementation for collecting and storing system logs.
 * @version 1.2.0
 * @date 2026-03-22
 *
 * @author ZHENG Robert (robert@hase-zheng.net)
 * @copyright Copyright (c) 2026 ZHENG Robert
 *
 * @license Apache-2.0
 */

#include "common/cli.hpp"
#include "common/config.hpp"
#include "common/pg_schema.hpp"

#include <crow.h>

#include <pqxx/pqxx>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <memory>
#include <string>
#include <thread>
#include <print>
#include <chrono>

namespace {

/**
 * @brief Constructs a database connection string.
 */
std::string dbConnString(const common::ServiceDbSettings& d) {
  return std::format("host={} port={} dbname={} user={} password={} connect_timeout=10", d.db_host,
                     d.db_port, d.db_name, d.db_user, d.db_password);
}

/**
 * @brief Performs database migration for log events.
 */
void migrate(pqxx::connection& c) {
  pqxx::work w(c);
  w.exec(R"(
    CREATE TABLE IF NOT EXISTS public.log_events (
      id BIGSERIAL PRIMARY KEY,
      level TEXT NOT NULL,
      message TEXT NOT NULL,
      context TEXT,
      log_time TIMESTAMPTZ,
      created_at TIMESTAMPTZ DEFAULT NOW()
    );
  )");
  w.commit();
}

/**
 * @brief Helper to create a JSON error response.
 */
crow::response jsonError(int code, std::string_view msg) {
  crow::response r{code, std::format(R"({{"error":"{}"}})", msg)};
  r.add_header("Content-Type", "application/json");
  return r;
}

/**
 * @brief Helper to create a JSON success response.
 */
crow::response jsonOk(std::string body) {
  crow::response r{200, std::move(body)};
  r.add_header("Content-Type", "application/json");
  return r;
}

} // namespace

int main(int argc, char** argv) {
  common::CliOptions cli{};
  if (auto err = common::parseCli(argc, argv, cli)) {
    std::fprintf(stderr, "%s\n", err->c_str());
    return 1;
  }
  const auto cfgPath = common::resolveConfigPath(cli);
  auto loaded = common::loadLogOnly(cfgPath);
  if (!loaded) {
    std::fprintf(stderr, "%s\n", loaded.error().c_str());
    return 1;
  }
  const auto& cfg = *loaded;

  std::shared_ptr<pqxx::connection> conn;
  try {
    conn = std::make_shared<pqxx::connection>(dbConnString(cfg.db));
  } catch (const std::exception& e) {
    std::fprintf(stderr, "database connect: %s\n", e.what());
    return 1;
  }
  
  try {
    if (!common::pgTableExists(*conn, "public", "log_events")) {
      migrate(*conn);
    } else if (!common::pgColumnExists(*conn, "public", "log_events", "log_time")) {
      pqxx::work w(*conn);
      w.exec("ALTER TABLE public.log_events ADD COLUMN log_time TIMESTAMPTZ;");
      w.commit();
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "database migration: %s\n", e.what());
    return 1;
  }

  const std::uint16_t workers =
      cfg.worker_threads > 0
          ? static_cast<std::uint16_t>(std::min<std::uint32_t>(cfg.worker_threads, 256))
          : static_cast<std::uint16_t>(std::max(1u, std::thread::hardware_concurrency()));

  std::print("Logging service starting on {}:{} with {} threads (LogLevel: {})\n", 
             cfg.listen_host, cfg.listen_port, workers, cfg.log_level);
  
  try {
    pqxx::work w(*conn);
    auto now = std::chrono::system_clock::now();
    std::string log_time = std::format("{:%FT%TZ}", now);
    std::string context = std::format(R"({{"port":{},"threads":{}}})", cfg.listen_port, workers);
    w.exec_params(
        "INSERT INTO public.log_events (level, message, context, log_time) VALUES ($1, $2, $3, $4)",
        cfg.log_level, "Service 'logging' started", context, log_time);
    w.commit();

    pqxx::read_transaction rt(*conn);
    long count = rt.exec("SELECT COUNT(*) FROM public.log_events")[0][0].as<long>();
    std::print("Startup log entry created. Total logs in DB: {}\n", count);
  } catch (const std::exception& e) {
    std::print(stderr, "Failed to log startup to DB: {}\n", e.what());
  }

  crow::SimpleApp app;

  CROW_ROUTE(app, "/health")
  ([] { return jsonOk(R"({"service":"logging","status":"ok"})"); });

  CROW_ROUTE(app, "/api/v1/logs")
      .methods(crow::HTTPMethod::Post)([conn](const crow::request& req) {
        crow::json::rvalue body;
        try { body = crow::json::load(req.body); } catch (...) { return jsonError(400, "invalid_json"); }
        if (body.t() != crow::json::type::Object || !body.has("level") || !body.has("message")) {
          return jsonError(400, "level_and_message_required");
        }
        const std::string level = body["level"].s();
        const std::string message = body["message"].s();
        std::string context;
        if (body.has("context")) context = body["context"].s();
        std::optional<std::string> logTime;
        if (body.has("log_time")) logTime = body["log_time"].s();

        if (level.empty() || message.empty()) return jsonError(400, "empty_fields");
        
        try {
          pqxx::work w(*conn);
          const auto r = w.exec_params(
              "INSERT INTO public.log_events (level, message, context, log_time) VALUES ($1, $2, NULLIF($3, ''), $4) RETURNING id",
              level, message, context, logTime);
          w.commit();
          const auto id = r[0][0].as<std::int64_t>();
          crow::json::wvalue ok;
          ok["id"] = id;
          ok["status"] = "stored";
          return crow::response{ok};
        } catch (const std::exception&) { return jsonError(500, "database_error"); }
      });

  app.bindaddr(cfg.listen_host).port(cfg.listen_port).concurrency(workers).run();

  try {
    pqxx::work w(*conn);
    auto now = std::chrono::system_clock::now();
    std::string log_time = std::format("{:%FT%TZ}", now);
    w.exec_params(
        "INSERT INTO public.log_events (level, message, log_time) VALUES ($1, $2, $3)",
        cfg.log_level, "Service 'logging' shutting down", log_time);
    w.commit();
  } catch (...) {}

  return 0;
}
