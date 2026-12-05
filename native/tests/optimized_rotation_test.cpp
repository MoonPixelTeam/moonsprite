#include "document.h"
#include "selection_tools.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int run(const std::filesystem::path& path){
 std::ifstream input(path);std::size_t count=0;input>>count;require(count==4560,"Actual legacy rotation oracle coverage");
 std::size_t different=0;
 for(std::size_t i=0;i<count;++i){int size,shape,enabled,n;double angle;input>>size>>shape>>angle>>enabled>>n;std::vector<moon::BrushSpan> expected;for(int row=0;row<n;++row){moon::BrushSpan span;input>>span.y>>span.left>>span.right;expected.push_back(span);}require(bool(input),"Rotation oracle parse");moon::BrushOptions brush;brush.size=size;brush.shape=moon::BrushShape(shape);brush.optimizedRotation=enabled!=0;
  const auto mask=moon::selectionBrushFootprint(brush,angle);std::vector<moon::BrushSpan> actual;for(auto span:mask.spans)if(span.right>=span.left)actual.push_back(span);require(actual.size()==expected.size(),"Rotation mask row count differs from actual legacy");for(std::size_t row=0;row<actual.size();++row)if(!(actual[row].y==expected[row].y&&actual[row].left==expected[row].left&&actual[row].right==expected[row].right))throw std::runtime_error("Rotation mask size="+std::to_string(size)+" shape="+std::to_string(shape)+" angle="+std::to_string(angle)+" enabled="+std::to_string(enabled)+" row="+std::to_string(row)+" actual="+std::to_string(actual[row].y)+","+std::to_string(actual[row].left)+","+std::to_string(actual[row].right)+" expected="+std::to_string(expected[row].y)+","+std::to_string(expected[row].left)+","+std::to_string(expected[row].right));
  if(shape==2&&angle&&size>2){brush.optimizedRotation=!brush.optimizedRotation;const auto alternate=moon::selectionBrushFootprint(brush,angle);std::set<std::pair<int,int>> a,b;for(auto span:mask.spans)for(int x=span.left;x<=span.right;++x)a.emplace(x,span.y);for(auto span:alternate.spans)for(int x=span.left;x<=span.right;++x)b.emplace(x,span.y);different+=a!=b;}
  if(shape==2&&size==8&&(angle==27||angle==-45||angle==27.5)){
   brush.optimizedRotation=enabled!=0;moon::Document document(32,32);const auto before=document.canvasPixels();document.beginStroke({16,16},0xff775533,brush,nullptr,angle,nullptr,false);document.configureStrokeDynamics(brush,nullptr,0xff775533,0xff775533,0);document.updateDynamicStroke({16,16},{16,16,size,100,double(angle),{}},true);auto result=before;for(auto span:expected)for(int x=span.left;x<=span.right;++x)result[std::size_t(16-mask.height/2+span.y)*32+16-mask.width/2+x]=0xff775533;require(document.canvasPixels()==result,"Actual dynamic paint differs from legacy footprint");require(document.commitStroke(),"Rotation transaction commit");document.undo();require(document.canvasPixels()==before,"Rotation Undo restores artwork");document.redo();require(document.canvasPixels()==result,"Rotation Redo restores artwork");
  }
 }
 require(different>100,"Both rotation algorithms and cache keys must be distinguished");std::cout<<count<<" actual legacy mask cases and dynamic brush/history checks passed\n";return 0;
}
}
int wmain(int argc,wchar_t** argv){try{require(argc==2,"Rotation oracle path required");return run(argv[1]);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
