#include "util.pc.h"

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <vector>

#include "logger.pc.h"
#include "tableau/protobuf/tableau.pb.h"

namespace tableau {
namespace {
// NOTE: Use a function-local thread_local (Meyers singleton) to avoid MSVC
// TLS destruction order issues at process exit under /MTd.
std::string& ErrMsgRef() {
  static thread_local std::string g_err_msg;
  return g_err_msg;
}
}  // namespace
const std::string& GetErrMsg() { return ErrMsgRef(); }
void SetErrMsg(const std::string& msg) { ErrMsgRef() = msg; }

const std::string kUnknownExt = ".unknown";
const std::string kJSONExt = ".json";
const std::string kTextExt = ".txtpb";
const std::string kBinExt = ".binpb";

namespace util {
bool ReadFile(const std::filesystem::path& filename, std::string& content) {
  std::ifstream file(filename);
  if (!file.is_open()) {
    SetErrMsg("failed to open " + filename.string() + ": " + strerror(errno));
    return false;
  }
  content.assign(std::istreambuf_iterator<char>(file), {});
  return true;
}

Format GetFormat(const std::filesystem::path& path) {
  auto ext = path.extension();
  if (ext == kJSONExt) {
    return Format::kJSON;
  } else if (ext == kTextExt) {
    return Format::kText;
  } else if (ext == kBinExt) {
    return Format::kBin;
  } else {
    return Format::kUnknown;
  }
}

const std::string& Format2Ext(Format fmt) {
  switch (fmt) {
    case Format::kJSON:
      return kJSONExt;
    case Format::kText:
      return kTextExt;
    case Format::kBin:
      return kBinExt;
    default:
      return kUnknownExt;
  }
}

#ifdef _WIN32
#undef GetMessage
#endif

// MapKeyFd returns the key FieldDescriptor of a map-entry message.
//
// ``Descriptor::map_key()`` is a convenience wrapper added in protobuf
// v3.12.0; on older runtimes we fall back to ``field(0)``, which is
// equivalent because map-entry messages always synthesize the key as
// field 0 (and value as field 1) per the proto3 wire-format contract.
inline const google::protobuf::FieldDescriptor* MapKeyFd(
    const google::protobuf::Descriptor* map_entry) {
#if GOOGLE_PROTOBUF_VERSION < 3012000
  return map_entry->field(0);
#else
  return map_entry->map_key();
#endif
}

// PatchMessage patches src into dst, which must be a message with the same descriptor.
//
// # Default PatchMessage mechanism
//   - scalar: Populated scalar fields in src are copied to dst.
//   - message: Populated singular messages in src are merged into dst by
//     recursively calling [xproto.PatchMessage], or replace dst message if
//     "PATCH_REPLACE" is specified for this field.
//   - list: The elements of every list field in src are appended to the
//     corresponded list fields in dst, or replace dst list if "PATCH_REPLACE"
//     is specified for this field.
//   - map: The entries of every map field in src are MERGED (different from
//     the behavior of proto.Merge) into the corresponding map field in dst,
//     or replace dst map if "PATCH_REPLACE" is specified for this field.
//   - unknown: The unknown fields of src are appended to the unknown
//     fields of dst (TODO: untested).
//
// # References:
//  - https://protobuf.dev/reference/cpp/api-docs/google.protobuf.message/#Reflection
//  - https://protobuf.dev/reference/cpp/api-docs/google.protobuf.descriptor/#Descriptor
//  - https://protobuf.dev/reference/cpp/api-docs/google.protobuf.descriptor/#FieldDescriptor
//  - https://protobuf.dev/reference/cpp/api-docs/google.protobuf.message/#Message.MergeFrom.details
bool PatchMessage(google::protobuf::Message& dst, const google::protobuf::Message& src) {
  const google::protobuf::Descriptor* dst_descriptor = dst.GetDescriptor();
  const google::protobuf::Descriptor* src_descriptor = src.GetDescriptor();
  // Ensure both messages are of the same type
  if (dst_descriptor != src_descriptor) {
    SetErrMsg("dst and src are not messages with the same descriptor");
    ATOM_ERROR("dst %s and src %s are not messages with the same descriptor",
               std::string(dst_descriptor->name()).c_str(), std::string(src_descriptor->name()).c_str());
    return false;
  }

  // Get the reflection and descriptor for the messages
  const google::protobuf::Reflection* dst_reflection = dst.GetReflection();
  const google::protobuf::Reflection* src_reflection = src.GetReflection();

  // List all populated fields
  std::vector<const google::protobuf::FieldDescriptor*> fields;
  src_reflection->ListFields(src, &fields);

  // Iterates over every populated field.
  for (auto fd : fields) {
    const tableau::FieldOptions& opts = GetExtension(fd->options(), tableau::field);
    tableau::Patch patch = opts.prop().patch();
    if (patch == tableau::PATCH_REPLACE) {
      dst_reflection->ClearField(&dst, fd);
    }
    if (fd->is_map()) {
      // Reference:
      // https://github.com/protocolbuffers/protobuf/blob/95ef4134d3f65237b7adfb66e5e7aa10fcfa1fa3/src/google/protobuf/map_field.cc#L500
      auto key_fd = MapKeyFd(fd->message_type());
      int src_count = src_reflection->FieldSize(src, fd);
      int dst_count = dst_reflection->FieldSize(dst, fd);
      switch (key_fd->cpp_type()) {
#define HANDLE_TYPE(CPPTYPE, METHOD, TYPENAME)                                       \
  case google::protobuf::FieldDescriptor::CPPTYPE_##CPPTYPE: {                       \
    std::unordered_map<TYPENAME, int> dst_key_index_map;                             \
    for (int i = 0; i < dst_count; i++) {                                            \
      auto&& entry = dst_reflection->GetRepeatedMessage(dst, fd, i);                 \
      TYPENAME key = entry.GetReflection()->Get##METHOD(entry, key_fd);              \
      dst_key_index_map[key] = i;                                                    \
    }                                                                                \
    for (int j = 0; j < src_count; j++) {                                            \
      auto&& src_entry = src_reflection->GetRepeatedMessage(src, fd, j);             \
      TYPENAME key = src_entry.GetReflection()->Get##METHOD(src_entry, key_fd);      \
      auto it = dst_key_index_map.find(key);                                         \
      if (it != dst_key_index_map.end()) {                                           \
        int index = it->second;                                                      \
        auto&& dst_entry = *dst_reflection->MutableRepeatedMessage(&dst, fd, index); \
        PatchMessage(dst_entry, src_entry);                                          \
      } else {                                                                       \
        PatchMessage(*dst_reflection->AddMessage(&dst, fd), src_entry);              \
      }                                                                              \
    }                                                                                \
    break;                                                                           \
  }

        HANDLE_TYPE(INT32, Int32, int32_t);
        HANDLE_TYPE(INT64, Int64, int64_t);
        HANDLE_TYPE(UINT32, UInt32, uint32_t);
        HANDLE_TYPE(UINT64, UInt64, uint64_t);
        HANDLE_TYPE(BOOL, Bool, bool);
        HANDLE_TYPE(STRING, String, std::string);
        default: {
          // other types are impossible to be protobuf map key
          ATOM_FATAL("invalid map key type: %d", key_fd->cpp_type());
          break;
        }
#undef HANDLE_TYPE
      }
    } else if (fd->is_repeated()) {
      // Reference:
      // https://github.com/protocolbuffers/protobuf/blob/95ef4134d3f65237b7adfb66e5e7aa10fcfa1fa3/src/google/protobuf/reflection_ops.cc#L68
      int count = src_reflection->FieldSize(src, fd);
      for (int j = 0; j < count; j++) {
        switch (fd->cpp_type()) {
#define HANDLE_TYPE(CPPTYPE, METHOD)                                                        \
  case google::protobuf::FieldDescriptor::CPPTYPE_##CPPTYPE: {                              \
    dst_reflection->Add##METHOD(&dst, fd, src_reflection->GetRepeated##METHOD(src, fd, j)); \
    break;                                                                                  \
  }

          HANDLE_TYPE(INT32, Int32);
          HANDLE_TYPE(INT64, Int64);
          HANDLE_TYPE(UINT32, UInt32);
          HANDLE_TYPE(UINT64, UInt64);
          HANDLE_TYPE(FLOAT, Float);
          HANDLE_TYPE(DOUBLE, Double);
          HANDLE_TYPE(BOOL, Bool);
          HANDLE_TYPE(STRING, String);
          HANDLE_TYPE(ENUM, Enum);
#undef HANDLE_TYPE

          case google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE: {
            const google::protobuf::Message& src_child = src_reflection->GetRepeatedMessage(src, fd, j);
            PatchMessage(*dst_reflection->AddMessage(&dst, fd), src_child);
            break;
          }
        }
      }
    } else {
      switch (fd->cpp_type()) {
#define HANDLE_TYPE(CPPTYPE, METHOD)                                             \
  case google::protobuf::FieldDescriptor::CPPTYPE_##CPPTYPE:                     \
    dst_reflection->Set##METHOD(&dst, fd, src_reflection->Get##METHOD(src, fd)); \
    break;

        HANDLE_TYPE(INT32, Int32);
        HANDLE_TYPE(INT64, Int64);
        HANDLE_TYPE(UINT32, UInt32);
        HANDLE_TYPE(UINT64, UInt64);
        HANDLE_TYPE(FLOAT, Float);
        HANDLE_TYPE(DOUBLE, Double);
        HANDLE_TYPE(BOOL, Bool);
        HANDLE_TYPE(STRING, String);
        HANDLE_TYPE(ENUM, Enum);
#undef HANDLE_TYPE

        case google::protobuf::FieldDescriptor::CPPTYPE_MESSAGE:
          const google::protobuf::Message& src_child = src_reflection->GetMessage(src, fd);
          PatchMessage(*dst_reflection->MutableMessage(&dst, fd), src_child);
          break;
      }
    }
  }

  dst_reflection->MutableUnknownFields(&dst)->MergeFrom(src_reflection->GetUnknownFields(src));
  return true;
}

#if TABLEAU_PB_LOG_LEGACY
// refer: https://github.com/protocolbuffers/protobuf/blob/v3.19.3/src/google/protobuf/stubs/logging.h
void ProtobufLogHandler(google::protobuf::LogLevel level, const char* filename, int line, const std::string& msg) {
#define TABLEAU_PB_LOG_INFO google::protobuf::LOGLEVEL_INFO
#define TABLEAU_PB_LOG_WARNING google::protobuf::LOGLEVEL_WARNING
#define TABLEAU_PB_LOG_ERROR google::protobuf::LOGLEVEL_ERROR
#define TABLEAU_PB_LOG_FATAL google::protobuf::LOGLEVEL_FATAL
#define TABLEAU_PB_LOG_LEVEL level
#define TABLEAU_PB_LOG_FILENAME filename
#define TABLEAU_PB_LOG_LINE line
#define TABLEAU_PB_LOG_MESSAGE msg.c_str()
#else
// refer: https://github.com/abseil/abseil-cpp/blob/20250512.1/absl/log/log_entry.h
void ProtobufAbslLogSink::Send(const absl::LogEntry& entry) {
#define TABLEAU_PB_LOG_INFO absl::LogSeverity::kInfo
#define TABLEAU_PB_LOG_WARNING absl::LogSeverity::kWarning
#define TABLEAU_PB_LOG_ERROR absl::LogSeverity::kError
#define TABLEAU_PB_LOG_FATAL absl::LogSeverity::kFatal
#define TABLEAU_PB_LOG_LEVEL entry.log_severity()
#define TABLEAU_PB_LOG_FILENAME std::string(entry.source_filename()).c_str()
#define TABLEAU_PB_LOG_LINE entry.source_line()
#define TABLEAU_PB_LOG_MESSAGE std::string(entry.text_message()).c_str()
#endif

  static const std::unordered_map<decltype(TABLEAU_PB_LOG_LEVEL), log::Level> kLevelMap = {
      {TABLEAU_PB_LOG_INFO, log::kInfo},
      {TABLEAU_PB_LOG_WARNING, log::kWarn},
      {TABLEAU_PB_LOG_ERROR, log::kError},
      {TABLEAU_PB_LOG_FATAL, log::kFatal}};
  log::Level lvl = log::kWarn;  // default
  auto iter = kLevelMap.find(TABLEAU_PB_LOG_LEVEL);
  if (iter != kLevelMap.end()) {
    lvl = iter->second;
  }
  ATOM_LOGGER_CALL(tableau::log::DefaultLogger(), lvl, "[libprotobuf %s:%d] %s", TABLEAU_PB_LOG_FILENAME,
                   TABLEAU_PB_LOG_LINE, TABLEAU_PB_LOG_MESSAGE);

#undef TABLEAU_PB_LOG_INFO
#undef TABLEAU_PB_LOG_WARNING
#undef TABLEAU_PB_LOG_ERROR
#undef TABLEAU_PB_LOG_FATAL
#undef TABLEAU_PB_LOG_LEVEL
#undef TABLEAU_PB_LOG_FILENAME
#undef TABLEAU_PB_LOG_LINE
#undef TABLEAU_PB_LOG_MESSAGE
}
}  // namespace util
}  // namespace tableau