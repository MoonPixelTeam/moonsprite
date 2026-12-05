#pragma once
#include <cmath>
#include <iomanip>
#include <locale>
#include <locale.h>
#include <sstream>
#include <stdexcept>
#include <string>
namespace moon {
// Adapt JSON.parse decimal overflow/underflow for WinRT's finite JSON parser.
// Consumers must treat nonfinite source numbers like null. Preserve strings,
// validate numeric grammar, and leave structural validation to the JSON parser.
inline std::string finiteJavaScriptJsonNumbers(const std::string& input){
 struct NumericLocale{_locale_t value=_create_locale(LC_NUMERIC,"C");~NumericLocale(){if(value)_free_locale(value);}};static const NumericLocale locale;if(!locale.value)throw std::runtime_error("Cannot initialize JSON numeric locale");
 std::string out;out.reserve(input.size());std::size_t i=0;auto digit=[](char c){return c>='0'&&c<='9';};
 while(i<input.size()){
  if(input[i]=='"'){out+=input[i++];while(i<input.size()){const auto c=input[i++];out+=c;if(c=='\\'){if(i<input.size())out+=input[i++];}else if(c=='"')break;}continue;}
  if(input[i]!='-'&&!digit(input[i])){out+=input[i++];continue;}
  const auto start=i;if(input[i]=='-')++i;if(i==input.size()||!digit(input[i]))return "!";
  if(input[i]=='0')++i;else while(i<input.size()&&digit(input[i]))++i;
  if(i<input.size()&&input[i]=='.'){++i;const auto fraction=i;while(i<input.size()&&digit(input[i]))++i;if(i==fraction)return "!";}
  if(i<input.size()&&(input[i]=='e'||input[i]=='E')){++i;if(i<input.size()&&(input[i]=='+'||input[i]=='-'))++i;const auto exponent=i;while(i<input.size()&&digit(input[i]))++i;if(i==exponent)return "!";}
  if(i<input.size()&&(digit(input[i])||input[i]=='.'||input[i]=='e'||input[i]=='E'||input[i]=='+'||input[i]=='-'))return "!";
  const auto token=input.substr(start,i-start);char* end=nullptr;const double number=_strtod_l(token.c_str(),&end,locale.value);if(end!=token.c_str()+token.size())return "!";
  if(std::isfinite(number)){std::ostringstream text;text.imbue(std::locale::classic());text<<std::setprecision(17)<<number;out+=text.str();}else out+="null";
 }
 return out;
}
}
