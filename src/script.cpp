#include "dating/script.hpp"
#include <algorithm>
#include <charconv>
#include <limits>

namespace dating::script {
namespace {
const std::set<std::string,std::less<>> pure={"range","len","abs","min","max","append","put"};
const std::set<std::string,std::less<>> base={"get","set_state","add_state","context","has_tag"};
const std::set<std::string,std::less<>> keywords={"False","True","None","and","or","not","in","if","elif","else","for","while","break","continue","pass","def","return","class","import","from","as","assert","async","await","del","except","finally","global","is","lambda","nonlocal","raise","try","with","yield"};
bool letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_';}
bool digit(char c){return c>='0'&&c<='9';}
enum class TokenKind {word,integer,string,symbol,newline,indent,dedent,end};
struct Token {TokenKind kind;std::string text;};
void scalar_utf8(std::string& out,std::uint32_t cp){
 if(cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))throw Error("script Unicode escape");
 if(cp<128)out+=static_cast<char>(cp);
 else if(cp<0x800){out+=static_cast<char>(0xc0|(cp>>6));out+=static_cast<char>(0x80|(cp&63));}
 else if(cp<0x10000){out+=static_cast<char>(0xe0|(cp>>12));out+=static_cast<char>(0x80|((cp>>6)&63));out+=static_cast<char>(0x80|(cp&63));}
 else{out+=static_cast<char>(0xf0|(cp>>18));out+=static_cast<char>(0x80|((cp>>12)&63));out+=static_cast<char>(0x80|((cp>>6)&63));out+=static_cast<char>(0x80|(cp&63));}
}
std::vector<Token> tokenize(std::string_view src){
 if(src.size()>source_limit||src.find('\0')!=std::string_view::npos)throw Error("script source budget or NUL");
 (void)unicode_length(src);
 std::vector<Token> out;std::vector<std::size_t> indents{0};std::vector<char> nesting;
 std::size_t p=0;bool beginning=true,logical=false;
 auto push=[&](TokenKind k,std::string text={}){if(out.size()>=4096)throw Error("script token budget");out.push_back({k,std::move(text)});};
 auto newline=[&]{if(nesting.empty()&&logical){push(TokenKind::newline);logical=false;}beginning=true;};
 while(p<src.size()){
  if(beginning){
   std::size_t indent=0;while(p<src.size()&&src[p]==' '){++p;++indent;}
   if(p<src.size()&&src[p]=='\t')throw Error("script indentation uses spaces");
   if(p==src.size())break;
   if(nesting.empty()&&src[p]!='#'&&src[p]!='\n'&&src[p]!='\r'){
    if(indent>indents.back()){if(indents.size()>depth_limit)throw Error("script indent budget");indents.push_back(indent);push(TokenKind::indent);}
    else{while(indent<indents.back()){indents.pop_back();push(TokenKind::dedent);}if(indent!=indents.back())throw Error("script indentation");}
   }
   beginning=false;
  }
  char c=src[p++];
  if(c=='#'){while(p<src.size()&&src[p]!='\n'&&src[p]!='\r')++p;continue;}
  if(c=='\r'||c=='\n'){if(c=='\r'&&p<src.size()&&src[p]=='\n')++p;newline();continue;}
  if(c==' '||c=='\t')continue;
  logical=true;
  if(letter(c)){
   auto start=p-1;while(p<src.size()&&(letter(src[p])||digit(src[p])))++p;
   push(TokenKind::word,std::string(src.substr(start,p-start)));continue;
  }
  if(digit(c)){
   auto start=p-1;while(p<src.size()&&digit(src[p]))++p;
   push(TokenKind::integer,std::string(src.substr(start,p-start)));continue;
  }
  if(c=='\''||c=='"'){
   std::string s;bool closed=false;
   while(p<src.size()){
    char b=src[p++];if(b==c){closed=true;break;}
    if(b=='\n'||b=='\r')throw Error("script multiline string unsupported");
    if(b!='\\'){s+=b;continue;}
    if(p==src.size())throw Error("script string escape");
    char e=src[p++];switch(e){
     case '\\':case '\'':case '"': s+=e;break;
     case 'n':s+='\n';break;case 'r':s+='\r';break;case 't':s+='\t';break;
     case 'b':s+='\b';break;case 'f':s+='\f';break;case 'a':s+='\a';break;case 'v':s+='\v';break;
     case 'x':case 'u':case 'U':{
      int n=e=='x'?2:e=='u'?4:8;std::uint32_t cp=0;
      for(int i=0;i<n;++i){if(p==src.size())throw Error("script hex escape");char h=src[p++];cp<<=4;if(digit(h))cp+=h-'0';else if(h>='a'&&h<='f')cp+=h-'a'+10;else if(h>='A'&&h<='F')cp+=h-'A'+10;else throw Error("script hex escape");}
      scalar_utf8(s,cp);break;
     }
     default:throw Error("unsupported script string escape");
    }
   }
   if(!closed)throw Error("unterminated script string");
   (void)Value(s);push(TokenKind::string,std::move(s));continue;
  }
  if(c=='('||c=='['||c=='{'){if(nesting.size()>=depth_limit)throw Error("script delimiter depth");nesting.push_back(c);}
  if(c==')'||c==']'||c=='}'){
   if(nesting.empty()||nesting.back()!=(c==')'?'(':c==']'?'[':'{'))throw Error("script delimiter mismatch");
   nesting.pop_back();
  }
  std::string op(1,c);
  if(p<src.size()){
   auto two=src.substr(p-1,2);
   if(two=="=="||two=="!="||two=="<="||two==">="||two=="+="||two=="-="||two=="*="||two=="%="||two=="//"){
    ++p;op=std::string(two);
    if(op=="//"&&p<src.size()&&src[p]=='='){++p;op+="=";}
   }
  }
  if(std::string_view("()[]{}:,+-*/%=<>!").find(c)==std::string_view::npos)throw Error("unsupported script token");
  push(TokenKind::symbol,std::move(op));
 }
 if(!nesting.empty())throw Error("unclosed script delimiter");
 if(logical)push(TokenKind::newline);
 while(indents.size()>1){indents.pop_back();push(TokenKind::dedent);}
 push(TokenKind::end);return out;
}
struct Expr {
 enum Kind {literal,local,list,map,binary,unary,boolean,compare,index,call} kind;
 std::string name;Value value;std::vector<Expr> args;std::vector<std::string> ops;std::size_t depth=1;
};
struct Stmt {
 enum Kind {assign,augment,expression,conditional,for_loop,while_loop,ret,brk,cont,pass} kind;
 std::string name,op;std::optional<Expr> expr;std::vector<Stmt> body,other;
};
struct Function {std::vector<std::string> params;std::vector<Stmt> body;};
}
struct Program::Data {
 Mode mode;std::map<std::string,Function,std::less<>> functions;std::vector<Stmt> body;
};
namespace {
class Parser {
 std::vector<Token> tokens_;std::size_t pos_=0,nodes_=0,depth_=0;
 Program::Data data_;
 struct Guard {std::size_t& n;explicit Guard(std::size_t& d):n(d){if(++n>depth_limit)throw Error("script syntax depth");}~Guard(){--n;}};
 const Token& token() const{return tokens_.at(pos_);}
 bool kind(TokenKind k)const{return token().kind==k;}
 bool at(std::string_view s)const{return (kind(TokenKind::word)||kind(TokenKind::symbol))&&token().text==s;}
 bool eat(std::string_view s){if(!at(s))return false;++pos_;return true;}
 bool eat(TokenKind k){if(!kind(k))return false;++pos_;return true;}
 void need(std::string_view s){if(!eat(s))throw Error("expected script token: "+std::string(s));}
 void need(TokenKind k){if(!eat(k))throw Error("expected script line/suite");}
 void count(){if(++nodes_>node_limit)throw Error("script syntax node budget");}
 std::string name(){
  if(!kind(TokenKind::word)||!valid_name(token().text)||keywords.contains(token().text))throw Error("invalid script name");
  return tokens_[pos_++].text;
 }
 Expr make(Expr::Kind k,std::string n={},std::vector<Expr> args={},Value v=Value(),std::vector<std::string> ops={}){
  count();std::size_t d=1;for(auto& e:args)d=std::max(d,1+e.depth);if(d>depth_limit)throw Error("script expression depth");
  return {k,std::move(n),std::move(v),std::move(args),std::move(ops),d};
 }
 Expr binary(std::string op,Expr a,Expr b){std::vector<Expr> v;v.push_back(std::move(a));v.push_back(std::move(b));return make(Expr::binary,std::move(op),std::move(v));}
 std::vector<Expr> args(std::string_view close,std::size_t limit){
  std::vector<Expr> a;if(eat(close))return a;
  do{if(a.size()>=limit)throw Error("script argument/collection budget");a.push_back(expr());if(eat(close))return a;need(",");if(eat(close))return a;}while(true);
 }
 Expr atom(){
  if(kind(TokenKind::integer)){
   auto s=tokens_[pos_++].text;std::int64_t n=0;auto r=std::from_chars(s.data(),s.data()+s.size(),n);
   if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||(s.size()>1&&s[0]=='0'))throw Error("script integer literal");
   return make(Expr::literal,{}, {},Value(n));
  }
  if(kind(TokenKind::string))return make(Expr::literal,{}, {},Value(tokens_[pos_++].text));
  if(eat("True"))return make(Expr::literal,{}, {},Value(true));
  if(eat("False"))return make(Expr::literal,{}, {},Value(false));
  if(eat("(")){auto e=expr();need(")");return e;}
  if(eat("["))return make(Expr::list,{},args("]",collection_limit));
  if(eat("{")){
   std::vector<Expr> a;if(!eat("}")){
    do{
     if(a.size()>=2*collection_limit)throw Error("script map budget");
     a.push_back(expr());need(":");a.push_back(expr());if(eat("}"))break;need(",");if(eat("}"))break;
    }while(true);
   }
   return make(Expr::map,{},std::move(a));
  }
  auto n=name();if(eat("("))return make(Expr::call,std::move(n),args(")",8));
  return make(Expr::local,std::move(n));
 }
 Expr postfix(){auto e=atom();while(eat("[")){auto i=expr();need("]");std::vector<Expr> a;a.push_back(std::move(e));a.push_back(std::move(i));e=make(Expr::index,{},std::move(a));}return e;}
 Expr unary(){
  Guard guard(depth_);
  if(at("+")||at("-")){auto op=tokens_[pos_++].text;std::vector<Expr> a;a.push_back(unary());return make(Expr::unary,std::move(op),std::move(a));}
  return postfix();
 }
 Expr product(){auto e=unary();while(at("*")||at("//")||at("%")){auto op=tokens_[pos_++].text;e=binary(std::move(op),std::move(e),unary());}return e;}
 Expr sum(){auto e=product();while(at("+")||at("-")){auto op=tokens_[pos_++].text;e=binary(std::move(op),std::move(e),product());}return e;}
 Expr comparison(){
  auto first=sum();std::vector<Expr> a;std::vector<std::string> ops;
  while(at("==")||at("!=")||at(">")||at("<")||at(">=")||at("<=")||at("in")||at("not")){
   if(a.empty())a.push_back(std::move(first));
   auto op=tokens_[pos_++].text;if(op=="not"){need("in");op="not in";}ops.push_back(op);a.push_back(sum());
  }
  return a.empty()?std::move(first):make(Expr::compare,{},std::move(a),Value(),std::move(ops));
 }
 Expr negation(){Guard guard(depth_);if(eat("not")){std::vector<Expr> a;a.push_back(negation());return make(Expr::unary,"not",std::move(a));}return comparison();}
 Expr conjunction(){auto first=negation();if(!eat("and"))return first;std::vector<Expr> a;a.push_back(std::move(first));do{a.push_back(negation());}while(eat("and"));return make(Expr::boolean,"and",std::move(a));}
 Expr expr(){Guard guard(depth_);auto first=conjunction();if(!eat("or"))return first;std::vector<Expr> a;a.push_back(std::move(first));do{a.push_back(conjunction());}while(eat("or"));return make(Expr::boolean,"or",std::move(a));}
 Stmt simple(){
  count();Stmt s{};if(eat("pass"))s.kind=Stmt::pass;
  else if(eat("break"))s.kind=Stmt::brk;
  else if(eat("continue"))s.kind=Stmt::cont;
  else if(eat("return")){s.kind=Stmt::ret;if(!kind(TokenKind::newline))s.expr=expr();}
  else{
   auto e=expr();
   if(at("=")||at("+=")||at("-=")||at("*=")||at("//=")||at("%=")){
    if(e.kind!=Expr::local)throw Error("script assignment requires local");
    auto op=tokens_[pos_++].text;s.kind=op=="="?Stmt::assign:Stmt::augment;s.name=std::move(e.name);s.op=op.substr(0,op.size()-1);s.expr=expr();
   }else{s.kind=Stmt::expression;s.expr=std::move(e);}
  }
  need(TokenKind::newline);return s;
 }
 std::vector<Stmt> suite(){
  need(":");if(!eat(TokenKind::newline))return {simple()};
  need(TokenKind::indent);std::vector<Stmt> out;
  while(!kind(TokenKind::dedent)){if(kind(TokenKind::end))throw Error("unclosed script suite");out.push_back(statement());}
  need(TokenKind::dedent);if(out.empty())throw Error("empty script suite");return out;
 }
 Stmt conditional(){
  Guard guard(depth_);count();Stmt s{};s.kind=Stmt::conditional;s.expr=expr();s.body=suite();
  if(eat("elif"))s.other.push_back(conditional());else if(eat("else"))s.other=suite();
  return s;
 }
 Stmt statement(){
  Guard guard(depth_);
  if(eat("if"))return conditional();
  if(eat("while")||eat("for")){
   count();Stmt s{};auto loop=tokens_[pos_-1].text;s.kind=loop=="while"?Stmt::while_loop:Stmt::for_loop;
   if(s.kind==Stmt::for_loop){s.name=name();need("in");}
   s.expr=expr();s.body=suite();return s;
  }
  return simple();
 }
 bool reserved(std::string_view n)const{return pure.contains(n)||base.contains(n)||life_names().contains(n)||data_.functions.contains(n);}
 void check_expr(const Expr& e){
  if(e.kind==Expr::local&&reserved(e.name))throw Error("script function is not a value");
  if(e.kind==Expr::call&&!data_.functions.contains(e.name)&&!pure.contains(e.name)&&
     !(data_.mode!=Mode::pure&&base.contains(e.name))&&!(data_.mode==Mode::life&&life_names().contains(e.name)))throw Error("unknown script function: "+e.name);
  for(auto& a:e.args)check_expr(a);
 }
 void check_block(const std::vector<Stmt>& block,bool function,bool loop){
  for(auto& s:block){
   if((s.kind==Stmt::assign||s.kind==Stmt::augment||s.kind==Stmt::for_loop)&&reserved(s.name))throw Error("reserved script local");
   if(s.kind==Stmt::ret&&!function)throw Error("script return outside function");
   if((s.kind==Stmt::brk||s.kind==Stmt::cont)&&!loop)throw Error("script loop control outside loop");
   if(s.expr)check_expr(*s.expr);
   check_block(s.body,function,loop||s.kind==Stmt::for_loop||s.kind==Stmt::while_loop);check_block(s.other,function,loop);
  }
 }
public:
 Parser(std::string_view src,Mode mode):tokens_(tokenize(src)),data_{mode,{},{}}{}
 Program::Data parse(){
  while(!kind(TokenKind::end)){
   if(eat("def")){
    count();auto f=name();if(reserved(f))throw Error("reserved or duplicate function");
    Function fn;need("(");
    if(!eat(")")){
     do{if(fn.params.size()>=8)throw Error("script parameter budget");auto a=name();if(std::find(fn.params.begin(),fn.params.end(),a)!=fn.params.end())throw Error("duplicate parameter");fn.params.push_back(std::move(a));if(eat(")"))break;need(",");if(eat(")"))break;}while(true);
    }
    fn.body=suite();data_.functions.emplace(std::move(f),std::move(fn));
   }else data_.body.push_back(statement());
  }
  for(auto& [n,f]:data_.functions){for(auto& a:f.params)if(reserved(a))throw Error("reserved parameter");check_block(f.body,true,false);}
  check_block(data_.body,false,false);
  if(data_.mode==Mode::pure&&(!data_.body.empty()||!data_.functions.contains("exported")))throw Error("pure export requires definitions only");
  return std::move(data_);
 }
};
using Env=std::map<std::string,Value,std::less<>>;
constexpr auto lo=-integer_limit,hi=integer_limit;
std::int64_t num(const Value& v){return v.as<std::int64_t>();}
const std::string& str(const Value& v){return v.as<std::string>();}
std::string key(const Value& v){auto k=str(v);require_id(k);return k;}
Value integer(std::int64_t n){return Value(n);}
bool nested_equal(const Value& a,const Value& b){
 if(a.is<bool>()&&b.is<std::int64_t>())return static_cast<std::int64_t>(a.as<bool>())==num(b);
 if(b.is<bool>()&&a.is<std::int64_t>())return static_cast<std::int64_t>(b.as<bool>())==num(a);
 return a==b;
}
Value binary(std::string_view op,const Value& a,const Value& b){
 if(op=="+"&&a.is<std::string>()&&b.is<std::string>())return Value(str(a)+str(b));
 auto x=num(a),y=num(b);
 if(op=="+")return integer(x+y);
 if(op=="-")return integer(x-y);
 if(op=="*")return integer(x*y); // Each operand <= 1e9, therefore product fits int64.
 if(op=="//"||op=="%"){
  if(y==0)throw Error("script division by zero");
  auto q=x/y,r=x%y;if(r&&((r<0)!=(y<0))){--q;r+=y;}
  return integer(op=="//"?q:r);
 }
 throw Error("script binary op");
}
struct Return {Value value;};
struct Break {};
struct Continue {};
class Machine {
 const Program::Data& program_;
 const std::function<bool(std::string_view)>& write_;
 const Tags* tags_;
 const ScriptContext& ctx_;
 const Capabilities& caps_;
 Fuel& fuel_;
 std::size_t depth_;
 void set(Env& env,const std::string& name,Value v){
  if(!env.contains(name)&&env.size()>=local_limit)throw Error("script local budget");
  env.insert_or_assign(name,std::move(v));
 }
 Value read(const Env& env,const std::string& name){
  auto i=env.find(name);if(i==env.end())throw Error("undefined script local: "+name);return i->second;
 }
 std::int64_t get(const std::string& k)const{auto i=state.find(k);return i==state.end()?0:i->second;}
 bool compare(std::string_view op,const Value& a,const Value& b){
  fuel_.spend(std::max(a.weight(),b.weight()));
  if(op=="==")return a==b;
  if(op=="!=")return !(a==b);
  if(op=="in"||op=="not in"){
   if(!a.scalar())throw Error("script membership scalar");
   bool present;
   if(b.is<Value::List>())present=std::any_of(b.as<Value::List>().begin(),b.as<Value::List>().end(),[&](auto& v){return nested_equal(a,v);});
   else if(b.is<Value::Map>()){auto& k=str(a);present=std::any_of(b.as<Value::Map>().begin(),b.as<Value::Map>().end(),[&](auto& v){return v.first==k;});}
   else if(b.is<std::string>())present=str(b).find(str(a))!=std::string::npos;
   else throw Error("script membership sequence");
   return op=="in"?present:!present;
  }
  if(!a.same_type(b))throw Error("script comparison type");
  int cmp;
  if(a.is<std::int64_t>())cmp=num(a)<num(b)?-1:num(a)>num(b)?1:0;
  else if(a.is<std::string>())cmp=str(a).compare(str(b));
  else throw Error("script ordered comparison type");
  if(op=="<")return cmp<0;
  if(op==">")return cmp>0;
  if(op=="<=")return cmp<=0;
  if(op==">=")return cmp>=0;
  throw Error("script comparison op");
 }
 Value eval(const Expr& e,Env& env){
  fuel_.spend();
  switch(e.kind){
   case Expr::literal:return e.value;
   case Expr::local:return read(env,e.name);
   case Expr::list:{
    Value::List list;for(auto& a:e.args)list.push_back(eval(a,env));return Value(std::move(list));
   }
   case Expr::map:{
    Value::Map map;std::set<std::string> keys;
    for(std::size_t i=0;i<e.args.size();i+=2){
     auto k=str(eval(e.args[i],env));if(!keys.insert(k).second)throw Error("duplicate script map key");
     map.emplace_back(std::move(k),eval(e.args[i+1],env));
    }return Value(std::move(map));
   }
   case Expr::binary:{auto a=eval(e.args[0],env);auto b=eval(e.args[1],env);return binary(e.name,a,b);}
   case Expr::unary:{auto v=eval(e.args[0],env);return e.name=="not"?Value(!v.truth()):integer(e.name=="-"?-num(v):num(v));}
   case Expr::boolean:{
    Value v;for(auto& a:e.args){v=eval(a,env);if(e.name=="and"?!v.truth():v.truth())break;}return v;
   }
   case Expr::compare:{
    auto a=eval(e.args[0],env);for(std::size_t i=0;i<e.ops.size();++i){auto b=eval(e.args[i+1],env);if(!compare(e.ops[i],a,b))return Value(false);a=std::move(b);}return Value(true);
   }
   case Expr::index:{auto a=eval(e.args[0],env);auto k=eval(e.args[1],env);return a.index(k);}
   case Expr::call:{Value::List args;for(auto& a:e.args)args.push_back(eval(a,env));return call(e.name,args);}
  }
  throw Error("script expression");
 }
 bool loop(const std::vector<Stmt>& body,Env& env){
  fuel_.spend();try{block(body,env);}catch(const Continue&){}catch(const Break&){return false;}return true;
 }
public:
 IntState state;
 Machine(const Program::Data& p,const IntState& initial,Fuel& f,const std::function<bool(std::string_view)>& w,const Tags* tags,
         const ScriptContext& ctx,const Capabilities& caps,std::size_t depth=0):
  program_(p),write_(w),tags_(tags),ctx_(ctx),caps_(caps),fuel_(f),depth_(depth),state(initial){
   if(initial.size()>4096||depth>call_limit)throw Error("script initial state/depth budget");
   for(auto& [k,v]:initial){require_id(k);if(v<lo||v>hi)throw Error("script initial state value");}
   for(auto& [k,c]:ctx){if(!valid_name(k)||!c.scalar())throw Error("script context scalar");}
   for(auto& [k,c]:caps)if(!life_names().contains(k)||!c)throw Error("unknown host capability");
 }
 Value call(const std::string& f,const Value::List& a){
  fuel_.spend();
  if(auto it=program_.functions.find(f);it!=program_.functions.end()){
   auto& fn=it->second;if(fn.params.size()!=a.size()||depth_>=call_limit)throw Error("script function arity/depth");
   Env env;for(std::size_t i=0;i<a.size();++i)set(env,fn.params[i],a[i]);
   ++depth_;
   struct Reset {std::size_t& d;~Reset(){--d;}} reset{depth_};
   try{block(fn.body,env);}catch(const Return& r){return r.value;}
   return Value(false);
  }
  if(program_.mode==Mode::life)if(auto it=caps_.find(f);it!=caps_.end())return it->second(a,fuel_,depth_);
  if(f=="range"&&a.size()>=1&&a.size()<=3){
   auto start=a.size()==1?0:num(a[0]),stop=a.size()==1?num(a[0]):num(a[1]),step=a.size()==3?num(a[2]):1;
   if(!step)throw Error("script range step");
   Value::List out;
   for(auto i=start;step>0?i<stop:i>stop;i+=step){
    if(out.size()>=collection_limit)throw Error("script range budget");
    out.emplace_back(i);
   }fuel_.spend(out.size());return Value(std::move(out));
  }
  if(f=="len"&&a.size()==1)return integer(static_cast<std::int64_t>(a[0].length()));
  if(f=="abs"&&a.size()==1)return integer(num(a[0])<0?-num(a[0]):num(a[0]));
  if((f=="min"||f=="max")&&!a.empty()){
   auto n=num(a[0]);for(auto& x:a)n=f=="min"?std::min(n,num(x)):std::max(n,num(x));return integer(n);
  }
  if(f=="append"&&a.size()==2){
   auto out=a[0].as<Value::List>();fuel_.spend(out.size()+1);out.push_back(a[1]);return Value(std::move(out));
  }
  if(f=="put"&&a.size()==3){
   auto out=a[0].as<Value::Map>();fuel_.spend(out.size()+1);auto k=str(a[1]);
   auto it=std::find_if(out.begin(),out.end(),[&](auto& v){return v.first==k;});
   if(it==out.end())out.emplace_back(k,a[2]);else it->second=a[2];return Value(std::move(out));
  }
  if(program_.mode!=Mode::pure){
   if(f=="get"&&a.size()==1)return integer(get(key(a[0])));
   if((f=="set_state"||f=="add_state")&&a.size()==2){
    auto k=key(a[0]);if(!write_||!write_(k))throw Error("script state write denied");
    auto v=integer(num(a[1])+(f=="add_state"?get(k):0));
    if(!state.contains(k)&&state.size()>=4096)throw Error("script global state budget");
    state[k]=num(v);return v;
   }
   if(f=="context"&&a.size()==1){
    auto k=str(a[0]);if(!valid_name(k))throw Error("script context name");auto i=ctx_.find(k);if(i==ctx_.end())throw Error("missing script context");return i->second;
   }
   if(f=="has_tag"&&a.size()==2&&tags_){auto e=key(a[0]);auto t=str(a[1]);require_tag(t);return Value(tags_->matches(e,{{t},{},{},false}));}
  }
  throw Error("invalid builtin call: "+f);
 }
 void block(const std::vector<Stmt>& block,Env& env){
  for(auto& s:block){
   fuel_.spend();
   switch(s.kind){
    case Stmt::assign:set(env,s.name,eval(*s.expr,env));break;
    case Stmt::augment:{auto a=read(env,s.name);auto b=eval(*s.expr,env);set(env,s.name,binary(s.op,a,b));break;}
    case Stmt::expression:(void)eval(*s.expr,env);break;
    case Stmt::conditional:this->block(eval(*s.expr,env).truth()?s.body:s.other,env);break;
    case Stmt::for_loop:{
     auto seq=eval(*s.expr,env).iterate();for(auto& v:seq){set(env,s.name,v);if(!loop(s.body,env))break;}break;
    }
    case Stmt::while_loop:while(eval(*s.expr,env).truth()){if(!loop(s.body,env))break;}break;
    case Stmt::ret:throw Return{s.expr?eval(*s.expr,env):Value(false)};
    case Stmt::brk:throw Break{};
    case Stmt::cont:throw Continue{};
    case Stmt::pass:break;
   }
  }
 }
};
}
Program::Program(std::string_view source,Mode mode):data_(std::make_shared<const Data>(Parser(source,mode).parse())){}
IntState Program::run(const IntState& state,Fuel& fuel,const std::function<bool(std::string_view)>& write,const Tags* tags,
                       const ScriptContext& ctx,const Capabilities& caps) const{
 if(data_->mode==Mode::pure||(!caps.empty()&&data_->mode!=Mode::life))throw Error("script program mode");
 Machine m(*data_,state,fuel,write,tags,ctx,caps);Env env;m.block(data_->body,env);return std::move(m.state);
}
Value Program::invoke(const Value::List& args,Fuel& fuel,std::size_t depth) const{
 if(data_->mode!=Mode::pure||args.size()>8)throw Error("export program mode or arity");
 const std::function<bool(std::string_view)> write;const ScriptContext ctx;const Capabilities caps;
 Machine m(*data_,{},fuel,write,nullptr,ctx,caps,depth);return m.call("exported",args);
}
}
