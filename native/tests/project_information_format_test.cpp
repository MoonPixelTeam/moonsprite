#include "project_information_format.h"
#include <iostream>
#include <iomanip>
#include <map>
#include <sstream>
#include <vector>
#include <cmath>
int main(){try{std::map<std::string,std::unique_ptr<moon::ProjectInformationFormat>> formats,homeFormats;std::string row;while(std::getline(std::cin,row)){std::vector<std::string> values;std::istringstream line(row);std::string value;while(std::getline(line,value,'\t'))values.push_back(value);if(values.size()!=5)throw std::runtime_error("Invalid format fixture");const auto key=values[0]+"/"+values[1];auto& format=formats[key];if(!format)format=std::make_unique<moon::ProjectInformationFormat>(values[0],values[1]);const auto time=format->timestamp(values[2]);if(std::isfinite(time))std::cout<<std::fixed<<std::setprecision(0)<<time;else std::cout<<"invalid";if(format->dateMilliseconds(time)!=format->date(values[2]))throw std::runtime_error("Numeric date adapter differs");std::cout<<'\t'<<format->date(values[2])<<'\t'<<format->number(std::stoull(values[3]));auto& home=homeFormats[key];if(!home)home=std::make_unique<moon::ProjectInformationFormat>(values[0],values[1],"MMddjjmm");std::cout<<'\t'<<(std::isfinite(time)&&time>0?home->dateMilliseconds(time):"-")<<'\t'<<format->storage(std::stoull(values[4]))<<'\n';}return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
