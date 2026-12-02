#include "logger.pc.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <filesystem>
#if __cplusplus >= 202002L
#include <format>
#endif
#include <iomanip>
#include <system_error>
#include <thread>
#include <unordered_map>

#include "util.pc.h"

#ifdef _WIN32
#define gettid() GetCurrentThreadId()
#else
#define gettid() syscall(SYS_gettid)
#endif

namespace tableau {
namespace log {

// clang-format off
static const std::unordered_map<int, std::string> kLevelMap = {
    {kTrace, "TRACE"},
    {kDebug, "DEBUG"},
    {kInfo, "INFO"},
    {kWarn, "WARN"},
    {kError, "ERROR"},
    {kFatal, "FATAL"}
};
// clang-format on

static Logger* g_default_logger;

Logger* DefaultLogger() {
  if (g_default_logger == nullptr) {
    g_default_logger = new Logger();
  }
  return g_default_logger;
}

void SetDefaultLogger(Logger* logger) {
  if (g_default_logger != nullptr) {
    delete g_default_logger;
  }
  g_default_logger = logger;
}

int Logger::Init(const std::filesystem::path& path, Level level) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) {
    SetErrMsg("failed to create log directory: " + ec.message());
    return ec.value();
  }
  ofs_.open(path, std::ofstream::out | std::ofstream::app);
  os_ = &ofs_;  // use file stream as output stream
  level_ = level;
  return 0;
}

void Logger::Log(const SourceLocation& loc, Level level, const char* format, ...) {
  if (level < level_) {
    return;
  }
  // scoped auto-release lock.
  std::unique_lock<std::mutex> lock(mutex_);
  static thread_local char content[1024] = {0};
  va_list ap;
  va_start(ap, format);
  vsnprintf(content, sizeof(content), format, ap);
  va_end(ap);

  LevelInfo level_info{level, kLevelMap.at(static_cast<int>(level))};
  writer_(os_, loc, level_info, content);
}

void DefaultWrite(std::ostream* os, const SourceLocation& loc, const LevelInfo& lvl, const std::string& content) {
  // clang-format off
  *os << Now() << "|"
    // << std::this_thread::get_id() << "|"
    << gettid() << "|"
    << lvl.name << "|" 
    << loc.filename << ":" << loc.line << "|" 
    << loc.funcname << "|" 
    << content
    << std::endl << std::flush;
  // clang-format on
}

std::ostream& operator<<(std::ostream& os, const Now&) {
  auto now = std::chrono::system_clock::now();
#if __cplusplus >= 202002L
  auto zt = std::chrono::zoned_time(std::chrono::current_zone(), std::chrono::floor<std::chrono::microseconds>(now));
  return os << std::format("{:%F %T}", zt);
#else
  static thread_local std::tm tm;
  auto now_t = std::chrono::system_clock::to_time_t(now);
#ifdef _WIN32
  localtime_s(&tm, &now_t);
#else
  localtime_r(&now_t, &tm);
#endif
  auto duration = now.time_since_epoch();
  auto secs = std::chrono::duration_cast<std::chrono::seconds>(duration);
  auto micros = std::chrono::duration_cast<std::chrono::microseconds>(duration - secs);
  return os << std::put_time(&tm, "%F %T") << "." << std::setw(6) << std::setfill('0') << micros.count();
#endif
}

}  // namespace log
}  // namespace tableau