#include <cstdint>
#include <string_view>

#include "consulate/io/Format.hpp"

using namespace consulate;

namespace {

struct NullSink {
  void write(std::string_view) noexcept {}
};

struct RestrictedType {};

}  // namespace

template <>
struct consulate::io::Formatter<RestrictedType> {
  static constexpr bool validate(const consulate::io::FormatSpec& spec) noexcept { return spec.type == '\0'; }
  static void format(const RestrictedType&, const consulate::io::FormatSpec&, consulate::io::OutputStream) noexcept {}
};

#if defined(TEST_FAIL_FMT_BAD_DEFAULT_SINK)
struct consulate::io::DefaultSink {
  using type = int;
};
#endif

int main() {
  NullSink sink;

#if defined(TEST_FAIL_FMT_UNCLOSED_BRACE)
  consulate::io::print(sink, "hello {", 1);
#elif defined(TEST_FAIL_FMT_STRAY_BRACE)
  consulate::io::print(sink, "hello }");
#elif defined(TEST_FAIL_FMT_TOO_FEW_ARGS)
  consulate::io::print(sink, "{} {}", 1);
#elif defined(TEST_FAIL_FMT_TOO_MANY_ARGS)
  consulate::io::print(sink, "{}", 1, 2);
#elif defined(TEST_FAIL_FMT_INDEX_OUT_OF_RANGE)
  consulate::io::print(sink, "{1}", 1);
#elif defined(TEST_FAIL_FMT_MIXED_INDEXING)
  consulate::io::print(sink, "{} {0}", 1);
#elif defined(TEST_FAIL_FMT_BAD_INT_SPEC)
  consulate::io::print(sink, "{:s}", 42);
#elif defined(TEST_FAIL_FMT_BAD_STR_SPEC)
  consulate::io::print(sink, "{:x}", "hello");
#elif defined(TEST_FAIL_FMT_INT_PRECISION)
  consulate::io::print(sink, "{:.2d}", 42);
#elif defined(TEST_FAIL_FMT_STR_ZERO_PAD)
  consulate::io::print(sink, "{:05}", "hi");
#elif defined(TEST_FAIL_FMT_RUNTIME_STRING)
  const char* runtime_fmt = "val={}";
  consulate::io::print(sink, runtime_fmt, 42);
#elif defined(TEST_FAIL_FMT_CUSTOM_REJECT)
  RestrictedType r{};
  consulate::io::print(sink, "{:x}", r);
#elif defined(TEST_FAIL_FMT_NO_DEFAULT_SINK)
  (void)sink;
  consulate::io::println("missing default sink");
#elif defined(TEST_FAIL_FMT_BAD_DEFAULT_SINK)
  (void)sink;
  consulate::io::println("invalid default sink");
#else
#error "Define a TEST_FAIL_FMT_* macro"
#endif

  return 0;
}
