#include "increment_controller.hpp"
#include "number_service.hpp"
#include "postgres_number_repository.hpp"
#include "stdout_logger.hpp"

#include <drogon/drogon.h>

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace {

constexpr unsigned short kApplicationPort = 8080;

// Обязательные параметры подключения не должны незаметно подменяться
// встроенными учётными данными или адресами.
std::string requiredEnv(const char* name) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        throw std::runtime_error(std::string(name) + " must be set and non-empty");
    }
    return value;
}

// Необязательные параметры имеют документированные значения по умолчанию,
// но остаются переопределяемыми через окружение.
std::string envOrDefault(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value == nullptr || *value == '\0' ? fallback : value;
}

// Ограничиваем вход так, чтобы вычисление n + 1 оставалось в пределах
// знакового int64_t и могло храниться в PostgreSQL BIGINT.
std::int64_t parseMaximumInput() {
    const auto raw = envOrDefault("MAX_INPUT", "9223372036854775806");
    std::int64_t value = 0;
    const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() ||
        value < 0 || value >= std::numeric_limits<std::int64_t>::max()) {
        throw std::runtime_error(
            "MAX_INPUT must be an integer from 0 to 9223372036854775806");
    }
    return value;
}

// Проверяем положительные целочисленные параметры до передачи их Drogon.
unsigned int parsePositiveUnsigned(const char* name,
                                   const std::string& fallback) {
    const auto raw = envOrDefault(name, fallback);
    unsigned int value = 0;
    const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() ||
        value == 0) {
        throw std::runtime_error(std::string(name) + " must be a positive integer");
    }
    return value;
}

// Тайм-аут может быть дробным, но должен быть конечным положительным числом.
double parsePositiveSeconds(const char* name, const std::string& fallback) {
    const auto raw = envOrDefault(name, fallback);
    double value = 0.0;
    const auto parsed = std::from_chars(
        raw.data(), raw.data() + raw.size(), value, std::chars_format::general);
    if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() ||
        !std::isfinite(value) || value <= 0.0) {
        throw std::runtime_error(std::string(name) + " must be a positive number of seconds");
    }
    return value;
}

// Проверяем настройки порта при запуске, чтобы обнаружить ошибку конфигурации
// сразу, а не превращать её позже в непонятную ошибку подключения.
unsigned short parsePort(const std::string& raw) {
    unsigned int value = 0;
    const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != raw.data() + raw.size() ||
        value == 0 || value > 65535) {
        throw std::runtime_error("DB_PORT must be an integer from 1 to 65535");
    }
    return static_cast<unsigned short>(value);
}

}  // namespace

// Собираем приложение в одной точке: выбираем конкретные адаптеры, передаём
// их сервису через интерфейсы и запускаем HTTP-сервер Drogon.
int main() {
    try {
        const auto maximum_input = parseMaximumInput();
        const auto application_threads = parsePositiveUnsigned("APP_THREADS", "8");
        const auto database_pool_size = parsePositiveUnsigned("DB_POOL_SIZE", "16");
        const auto database_timeout = parsePositiveSeconds("DB_TIMEOUT_SECONDS", "5");

        const auto database_host = requiredEnv("DB_HOST");
        const auto database_port = parsePort(requiredEnv("DB_PORT"));
        const auto database_name = requiredEnv("DB_NAME");
        const auto database_user = requiredEnv("DB_USER");
        const auto database_password = requiredEnv("DB_PASSWORD");

        Json::Value config(Json::objectValue);
        Json::Value listeners(Json::arrayValue);
        Json::Value listener(Json::objectValue);
        listener["address"] = "0.0.0.0";
        listener["port"] = static_cast<Json::UInt>(kApplicationPort);
        listeners.append(listener);
        config["listeners"] = listeners;

        Json::Value db_clients(Json::arrayValue);
        Json::Value db(Json::objectValue);
        db["name"] = "default";
        db["rdbms"] = "postgresql";
        db["host"] = database_host;
        db["port"] = static_cast<Json::UInt>(database_port);
        db["dbname"] = database_name;
        db["user"] = database_user;
        db["passwd"] = database_password;
        db["number_of_connections"] = static_cast<Json::UInt>(database_pool_size);
        db["is_fast"] = false;
        db["timeout"] = database_timeout;
        db_clients.append(db);
        config["db_clients"] = db_clients;

        // Запускаем восемь рабочих потоков; уровень логов самого Drogon оставляем на WARN,
        // а бизнес-события записываем отдельно через stdout_logger.
        drogon::app()
            .loadConfigJson(config)
            .setThreadNum(application_threads)
            .setLogLevel(trantor::Logger::kWarn);

        auto repository = std::make_shared<linear_service::PostgresNumberRepository>(
            [] { return drogon::app().getDbClient(); });
        auto service = std::make_shared<linear_service::NumberService>(
            repository, maximum_input);
        linear_service::registerIncrementRoutes(std::move(service));

        linear_service::logging::write(
            "INFO service=linear-service listening=0.0.0.0:" +
            std::to_string(kApplicationPort) + " maximum_input=" +
            std::to_string(maximum_input));
        drogon::app().run();
    } catch (const std::exception& error) {
        linear_service::logging::write(
            "FATAL code=STARTUP_FAILED detail=\"" +
            linear_service::logging::escapeField(error.what()) + "\"");
        return 1;
    }
    return 0;
}
