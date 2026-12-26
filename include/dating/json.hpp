#pragma once
#include <utility>
#include <initializer_list>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace dating {
using Error = std::runtime_error;
// Engine subset: JSON strings, signed 64-bit integers, booleans, null, arrays, objects.
// No floating point, non-finite numbers, or implicit conversions.
struct Json {
 using Array=std::vector<Json>;
 using Object=std::map<std::string,Json,std::less<>>;
 using Value=std::variant<std::nullptr_t,bool,std::int64_t,std::string,Array,Object>;
 Value value=nullptr;
 Json()=default;
 Json(std::nullptr_t):value(nullptr){}
 explicit Json(bool v):value(v){}
 explicit Json(std::int64_t v):value(v){}
 explicit Json(std::string v):value(std::move(v)){}
 explicit Json(const char* v):value(std::string(v)){}
 explicit Json(Array v):value(std::move(v)){}
 explicit Json(Object v):value(std::move(v)){}
 template<class T> bool is() const {return std::holds_alternative<T>(value);}
 template<class T> const T& as() const {
  auto p=std::get_if<T>(&value);if(!p)throw Error("JSON type");return *p;
 }
 const Json& at(std::string_view key) const;
 const Json* get(std::string_view key) const;
 bool operator==(const Json&) const=default;
};
struct JsonLimits {std::size_t bytes=8u*1024u*1024u,nodes=500000,depth=64;};
Json parse_json(std::string_view text,JsonLimits limits={});
std::string dump_json(const Json& value);
// Canonical ASCII-escaped compact JSON, matching the Python reference serializer.
std::string dump_json_ascii(const Json& value);
void fields(const Json& value,std::initializer_list<std::string_view> required,
            std::initializer_list<std::string_view> optional={});
std::int64_t bounded_integer(const Json&,std::int64_t lo,std::int64_t hi);
const Json::Array& bounded_array(const Json&,std::size_t max);
}
