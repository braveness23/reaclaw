#include "config/config.h"

#include "util/logging.h"

#include <filesystem>
#include <fstream>
#include <string>

#include <json.hpp>
#include <openssl/rand.h>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace ReaClaw {

namespace {

// Baseline for keys missing from an existing config.json. Changing host or key
// here would alter installs that rely on the omitted-key behavior (a config
// without server.host listens on all interfaces); first-run values belong in
// first_run_config().
json default_config() {
    return {{"server", {{"host", "0.0.0.0"}, {"port", 9091}, {"thread_pool_size", 4}}},
            {"tls",
             {{"enabled", true},
              {"generate_if_missing", true},
              {"cert_file", ""},
              {"key_file", ""}}},
            {"auth", {{"type", "api_key"}, {"key", "sk_change_me"}}},
            {"database", {{"path", ""}}},
            {"script_security",
             {{"validate_syntax", true},
              {"log_all_executions", true},
              {"max_script_size_kb", 512}}},
            {"logging", {{"level", "info"}, {"file", ""}, {"format", "text"}}},
            {"learning",
             {{"enabled", false},
              {"window_seconds", 180},
              {"min_support", 3},
              {"min_confidence", 0.3}}},
            {"semantic_search",
             {{"enabled", false},
              {"ollama_url", "http://127.0.0.1:11434"},
              {"model", "nomic-embed-text"}}},
            {"streaming",
             {{"ffmpeg_path", "ffmpeg"},
              {"video_fps", 10},
              {"video_quality", 5},
              {"audio_monitor_source", ""},
              {"audio_bitrate_kbps", 128},
              {"max_duration_minutes", 10}}}};
}

// Returns an empty string if the system RNG fails.
std::string random_api_key() {
    unsigned char bytes[32];
    if (RAND_bytes(bytes, sizeof(bytes)) != 1)
        return "";
    static const char* kHex = "0123456789abcdef";
    std::string key = "sk_";
    for (unsigned char b : bytes) {
        key += kHex[b >> 4];
        key += kHex[b & 0x0f];
    }
    return key;
}

// The API can run scripts, so a fresh install must not be reachable from the
// network or accept a publicly known key.
json first_run_config(const std::string& api_key) {
    json j = default_config();
    j["server"]["host"] = "127.0.0.1";
    j["auth"]["key"] = api_key;
    return j;
}

template <typename T>
T jval(const json& j, const std::string& key, T def) {
    try {
        if (j.contains(key) && !j[key].is_null())
            return j[key].get<T>();
    } catch (...) {
    }
    return def;
}

}  // namespace

bool Config::load(Config& cfg, const std::string& resource_path) {
    cfg.resource_dir = resource_path + "/reaclaw/";
    cfg.certs_dir = cfg.resource_dir + "certs/";
    cfg.scripts_dir = cfg.resource_dir + "scripts/";

    std::error_code ec;
    fs::create_directories(cfg.resource_dir, ec);
    fs::create_directories(cfg.certs_dir, ec);
    fs::create_directories(cfg.scripts_dir, ec);

    const std::string config_path = cfg.resource_dir + "config.json";

    json j = default_config();

    if (!fs::exists(config_path)) {
        const std::string api_key = random_api_key();
        if (api_key.empty()) {
            Log::error("Cannot generate an API key: system RNG failed");
            return false;
        }
        j = first_run_config(api_key);
        Log::info("Config not found; writing defaults with a new API key to: " + config_path);
        std::ofstream f(config_path);
        if (!f) {
            Log::error("Cannot create config file: " + config_path);
            return false;
        }
        // Restrict access before the key is written.
        fs::permissions(config_path, fs::perms::owner_read | fs::perms::owner_write, ec);
        f << j.dump(4);
        f.close();
        if (!f) {
            Log::error("Cannot write config file: " + config_path);
            return false;
        }
    } else {
        std::ifstream f(config_path);
        if (!f) {
            Log::error("Cannot read config file: " + config_path);
            return false;
        }
        try {
            json parsed;
            f >> parsed;
            j.merge_patch(parsed);
        } catch (const std::exception& e) {
            Log::error(std::string("Config parse error: ") + e.what());
            return false;
        }
    }

    auto& srv = j["server"];
    cfg.host = jval<std::string>(srv, "host", "0.0.0.0");
    cfg.port = jval<int>(srv, "port", 9091);
    cfg.thread_pool_size = jval<int>(srv, "thread_pool_size", 4);

    auto& tls = j["tls"];
    cfg.tls_enabled = jval<bool>(tls, "enabled", true);
    cfg.tls_generate_if_missing = jval<bool>(tls, "generate_if_missing", true);
    cfg.tls_cert_file = jval<std::string>(tls, "cert_file", "");
    cfg.tls_key_file = jval<std::string>(tls, "key_file", "");

    auto& auth = j["auth"];
    cfg.auth_type = jval<std::string>(auth, "type", "api_key");
    cfg.auth_key = jval<std::string>(auth, "key", "sk_change_me");

    cfg.db_path = jval<std::string>(j["database"], "path", "");
    if (cfg.db_path.empty())
        cfg.db_path = cfg.resource_dir + "reaclawdb.sqlite";

    auto& ss = j["script_security"];
    cfg.validate_syntax = jval<bool>(ss, "validate_syntax", true);
    cfg.log_all_executions = jval<bool>(ss, "log_all_executions", true);
    cfg.max_script_size_kb = jval<int>(ss, "max_script_size_kb", 512);

    auto& log = j["logging"];
    cfg.log_level = jval<std::string>(log, "level", "info");
    cfg.log_file = jval<std::string>(log, "file", "");
    cfg.log_format = jval<std::string>(log, "format", "text");

    auto& learn = j["learning"];
    cfg.learning_enabled = jval<bool>(learn, "enabled", false);
    cfg.learning_window_seconds = jval<int>(learn, "window_seconds", 180);
    cfg.learning_min_support = jval<int>(learn, "min_support", 3);
    cfg.learning_min_confidence = jval<double>(learn, "min_confidence", 0.3);

    auto& sem = j["semantic_search"];
    cfg.semantic_search_enabled = jval<bool>(sem, "enabled", false);
    cfg.semantic_search_ollama_url = jval<std::string>(sem, "ollama_url", "http://127.0.0.1:11434");
    cfg.semantic_search_model = jval<std::string>(sem, "model", "nomic-embed-text");

    auto& stream = j["streaming"];
    cfg.streaming_ffmpeg_path = jval<std::string>(stream, "ffmpeg_path", "ffmpeg");
    cfg.streaming_video_fps = jval<int>(stream, "video_fps", 10);
    cfg.streaming_video_quality = jval<int>(stream, "video_quality", 5);
    cfg.streaming_audio_monitor_source = jval<std::string>(stream, "audio_monitor_source", "");
    cfg.streaming_audio_bitrate_kbps = jval<int>(stream, "audio_bitrate_kbps", 128);
    cfg.streaming_max_duration_minutes = jval<int>(stream, "max_duration_minutes", 10);

    // Resolve TLS cert/key paths (user-supplied or derived from certs_dir)
    if (!cfg.tls_cert_file.empty()) {
        cfg.resolved_cert_path = cfg.tls_cert_file;
        cfg.resolved_key_path = cfg.tls_key_file;
    } else {
        cfg.resolved_cert_path = cfg.certs_dir + "reaclaw.crt";
        cfg.resolved_key_path = cfg.certs_dir + "reaclaw.key";
    }

    return true;
}

bool Config::save() const {
    json j = {{"server", {{"host", host}, {"port", port}, {"thread_pool_size", thread_pool_size}}},
              {"tls",
               {{"enabled", tls_enabled},
                {"generate_if_missing", tls_generate_if_missing},
                {"cert_file", tls_cert_file},
                {"key_file", tls_key_file}}},
              {"auth", {{"type", auth_type}, {"key", auth_key}}},
              {"database", {{"path", db_path}}},
              {"script_security",
               {{"validate_syntax", validate_syntax},
                {"log_all_executions", log_all_executions},
                {"max_script_size_kb", max_script_size_kb}}},
              {"logging", {{"level", log_level}, {"file", log_file}, {"format", log_format}}},
              {"learning",
               {{"enabled", learning_enabled},
                {"window_seconds", learning_window_seconds},
                {"min_support", learning_min_support},
                {"min_confidence", learning_min_confidence}}},
              {"semantic_search",
               {{"enabled", semantic_search_enabled},
                {"ollama_url", semantic_search_ollama_url},
                {"model", semantic_search_model}}},
              {"streaming",
               {{"ffmpeg_path", streaming_ffmpeg_path},
                {"video_fps", streaming_video_fps},
                {"video_quality", streaming_video_quality},
                {"audio_monitor_source", streaming_audio_monitor_source},
                {"audio_bitrate_kbps", streaming_audio_bitrate_kbps},
                {"max_duration_minutes", streaming_max_duration_minutes}}}};

    std::ofstream f(resource_dir + "config.json");
    if (!f)
        return false;
    f << j.dump(4);
    return true;
}

}  // namespace ReaClaw
