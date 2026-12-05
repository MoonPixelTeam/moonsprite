#include "painting_cursor.h"
#include <fstream>
#include <filesystem>
#include <cmath>
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv){try{
 if(argc!=2)throw std::runtime_error("Expected actual legacy painting cursor oracle");std::ifstream input(argv[1]);int count=0;input>>count;if(count<1)throw std::runtime_error("Missing cursor oracle");
 for(int i=0;i<count;++i){std::string role;double scale;int shape,local,selection,aligned,ui,visible;float x,y,size;input>>role>>shape>>scale>>local>>selection>>aligned>>ui>>visible>>x>>y>>size;if(!input)throw std::runtime_error("Truncated cursor oracle");const auto plan=moon::paintingCursorPlan(role,shape,scale,local!=0,selection!=0,aligned?88.25f:101.f,aligned?67.5f:79.f,ui);if(plan.visible!=bool(visible)||(visible&&(std::abs(plan.target.x-x)>.001||std::abs(plan.target.y-y)>.001||std::abs(plan.target.w-size)>.001||std::abs(plan.target.h-size)>.001)))throw std::runtime_error("Legacy cursor descriptor mismatch case="+std::to_string(i));}
 std::ifstream sampling(std::filesystem::path(argv[1]).parent_path()/"painting-cursor-sampling.txt");if(!sampling)throw std::runtime_error("Missing actual Canvas sampling oracle");int samples=0,size;while(sampling>>size)for(int x=0;x<size;++x){if(x==0)++samples;int expected;if(!(sampling>>expected)||moon::cursorSourceCoordinate(x,32,size)!=expected)throw std::runtime_error("Actual Canvas nearest pixel sampling differs");}
 if(samples!=6)throw std::runtime_error("Expected all six cursor sample scales");
 std::cout<<count<<" actual legacy shape/scale/alignment/local/selection descriptors passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
