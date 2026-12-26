#pragma once
#include "dating/world.hpp"
#include <memory>

namespace dating::script {
inline constexpr std::int64_t integer_limit=1000000000;
inline constexpr std::size_t source_limit=16384, node_limit=1024, depth_limit=32,
    fuel_limit=8192, call_limit=16, collection_limit=256, string_limit=1024, local_limit=64;

std::size_t unicode_length(std::string_view);
bool valid_name(std::string_view);

// Immutable shared value storage: only scalars and flat, bounded collections.
// Maps retain insertion order, including across put() and for loops.
class Value {
public:
 using List=std::vector<Value>;
 using Map=std::vector<std::pair<std::string,Value>>;
 using Data=std::variant<bool,std::int64_t,std::string,List,Map>;
private:
 std::shared_ptr<const Data> data_;
public:
 Value():Value(false){}
 explicit Value(bool);
 explicit Value(std::int64_t);
 explicit Value(std::string);
 explicit Value(const char* v):Value(std::string(v)){}
 explicit Value(List);
 explicit Value(Map);
 template<class T> bool is() const{return std::holds_alternative<T>(*data_);}
 template<class T> const T& as() const{
  auto p=std::get_if<T>(data_.get());if(!p)throw Error("script value type");return *p;
 }
 bool scalar() const;
 bool truth() const;
 std::size_t length() const;
 std::size_t weight() const;
 Value index(const Value&) const;
 List iterate() const;
 bool operator==(const Value&) const;
 bool same_type(const Value& b) const{return data_->index()==b.data_->index();}
 static Value from_json(const Json&);
 Json to_json() const;
};
class Fuel {
 std::size_t remaining_;
public:
 explicit Fuel(std::size_t steps=fuel_limit);
 void spend(std::size_t units=1);
 std::size_t remaining() const{return remaining_;}
};
// Capability names are a closed engine-defined set. The native host is trusted;
// callers must stage host mutations and publish only after successful execution.
using Capability=std::function<Value(const Value::List&,Fuel&,std::size_t)>;
using Capabilities=std::map<std::string,Capability,std::less<>>;
using ScriptContext=std::map<std::string,Value,std::less<>>;
const std::set<std::string,std::less<>>& life_names();
enum class Mode {base, life, pure};
class Program {
public:
 struct Data;
private:
 std::shared_ptr<const Data> data_;
public:
 explicit Program(std::string_view source,Mode mode=Mode::base);
 // Integer state never changes in-place; capability mutations are the host's responsibility.
 IntState run(const IntState&,Fuel&,const std::function<bool(std::string_view)>& write={},
              const Tags* tags=nullptr,const ScriptContext& context={},
              const Capabilities& capabilities={}) const;
 Value invoke(const Value::List&,Fuel&,std::size_t depth=0) const;
};
}
