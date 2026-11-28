#include "project_reader.h"
#include "project_zip_writer.h"
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace moon::project;
namespace {
void check(bool ok,const char* message) {if(!ok) throw std::runtime_error(message);}
Bytes load(const std::filesystem::path& path) {std::ifstream in(path,std::ios::binary);if(!in) throw std::runtime_error("Missing fixture");return Bytes(std::istreambuf_iterator<char>(in),{});}
void put16(Bytes& b,std::size_t at,unsigned n) {b.at(at)=n&255;b.at(at+1)=n>>8;}
void put32(Bytes& b,std::size_t at,unsigned n) {for(int i=0;i<4;++i)b.at(at+i)=(n>>(8*i))&255;}
std::uint16_t get16(const Bytes& b,std::size_t at){return b.at(at)|(std::uint16_t(b.at(at+1))<<8);}
std::uint32_t get32(const Bytes& b,std::size_t at){std::uint32_t value=0;for(int n=0;n<4;++n)value|=std::uint32_t(b.at(at+n))<<(8*n);return value;}
std::uint64_t get64(const Bytes& b,std::size_t at){return std::uint64_t(get32(b,at))|(std::uint64_t(get32(b,at+4))<<32);}
void put64(Bytes& b,std::size_t at,std::uint64_t value){for(int n=0;n<8;++n)b.at(at+n)=static_cast<std::uint8_t>(value>>(8*n));}
template<class F> void rejects(F work,ErrorKind kind) {try {work();} catch(const Error& e) {check(e.kind==kind,"Wrong diagnostic category");return;}throw std::runtime_error("Corrupt/unsupported input accepted");}
Archive archive(const Bytes& b,Limits limits={}) {return Archive(std::make_shared<const Bytes>(b),limits);}
void verifyZip64(const std::filesystem::path& dir){
 const auto original=archive(load(dir/"legacy-0.zip"));
 for(const auto* file:{"zip64-0.zip","zip64-6.zip","zip64-local.zip","zip64-field-0.zip","zip64-field-1.zip","zip64-field-2.zip","zip64-field-3.zip","zip64-classic-end.zip","zip64-descriptor.zip","zip64-comment.zip"}){
  const auto bytes=load(dir/file);const auto zip=archive(bytes);check(zip.entries().size()==original.entries().size(),"ZIP64 entry count");
  for(const auto& [name,entry]:original.entries()){check(zip.read(name,256*1024*1024)==original.read(name,256*1024*1024),"ZIP64 actual legacy payload changed");check(bool(zip.storedBacking(name))==(zip.entries().at(name).method==0),"ZIP64 retains existing stored backing policy");}
 }
 const auto bytes=load(dir/"zip64-0.zip");const auto locator=bytes.size()-42,record=static_cast<std::size_t>(get64(bytes,locator+8)),central=static_cast<std::size_t>(get64(bytes,record+48));const auto field=central+46+get16(bytes,central+28);Limits limits;limits.maxEntries=3;rejects([&]{archive(bytes,limits);},ErrorKind::Limit);limits=Limits{};limits.expandedBytes=1;rejects([&]{archive(bytes,limits);},ErrorKind::Limit);
 auto invalid=bytes;put32(invalid,locator,0);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put64(invalid,locator+8,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put64(invalid,record+4,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put32(invalid,record,0);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put32(invalid,locator+16,2);rejects([&]{archive(invalid);},ErrorKind::Unsupported);
 invalid=bytes;put32(invalid,record+16,1);rejects([&]{archive(invalid);},ErrorKind::Unsupported);
 invalid=bytes;put64(invalid,record+24,1);rejects([&]{archive(invalid);},ErrorKind::Unsupported);
 invalid=bytes;put64(invalid,record+40,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put64(invalid,record+48,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put64(invalid,record+24,UINT64_MAX);put64(invalid,record+32,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Limit);
 invalid=bytes;put16(invalid,field,0xbeef);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put16(invalid,field+2,8);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 invalid=bytes;put16(invalid,field+2,0xffff);rejects([&]{archive(invalid);},ErrorKind::Corrupt);
 for(const auto offset:{4u,12u,20u}){invalid=bytes;put64(invalid,field+offset,UINT64_MAX);rejects([&]{archive(invalid);},ErrorKind::Limit);}
 invalid=bytes;put32(invalid,field+28,1);rejects([&]{archive(invalid);},ErrorKind::Unsupported);
 const auto zip=archive(bytes);const auto& entry=zip.entries().at("manifest.json");const auto local=std::size_t(entry.offset)+30+get16(bytes,entry.offset+26);
 invalid=bytes;put16(invalid,local,0xbeef);const auto missingLocal=archive(invalid);rejects([&]{missingLocal.read("manifest.json",1024);},ErrorKind::Corrupt);
 invalid=bytes;put64(invalid,local+4,get64(bytes,local+4)+1);const auto wrongLocal=archive(invalid);rejects([&]{wrongLocal.read("manifest.json",1024);},ErrorKind::Corrupt);
 invalid=bytes;invalid.at(entry.offset+30+get16(bytes,entry.offset+26)+get16(bytes,entry.offset+28))^=1;const auto badCrc=archive(invalid);rejects([&]{badCrc.read("manifest.json",1024);},ErrorKind::Corrupt);
 const auto empty=archive(load(dir/"zip64-empty.zip"));check(empty.entries().empty(),"Empty ZIP64 directory");rejects([&]{empty.read("manifest.json",0);},ErrorKind::Corrupt);const auto classicMaximum=archive(load(dir/"zip32-max-count.zip"));check(classicMaximum.entries().size()==65535&&classicMaximum.read("empty/65534",0).empty(),"Classic ZIP32 exact maximum count must not require ZIP64 locator");
 std::map<std::string,Bytes> files;for(unsigned n=0;n<65536;++n){auto name="empty/"+std::to_string(n+100000).substr(1);files.emplace(name,Bytes{});if(n<65534)continue;files.begin()->second={1,2,3};files.rbegin()->second={4,5,6};const auto encoded=encodeResourceArchive(files);const auto restored=archive(encoded);check(restored.entries().size()==files.size()&&restored.read(files.begin()->first,3)==files.begin()->second&&restored.read(files.rbegin()->first,3)==files.rbegin()->second,"ZIP64 native writer and reader boundary roundtrip");std::ofstream output(dir/("native-zip64-"+std::to_string(files.size())+".zip"),std::ios::binary);output.write(reinterpret_cast<const char*>(encoded.data()),encoded.size());check(bool(output),"Cannot write owned ZIP64 roundtrip fixture");Limits budget;budget.maxEntries=files.size()-1;rejects([&]{encodeResourceArchive(files,budget);},ErrorKind::Limit);budget=Limits{};budget.archiveBytes=encoded.size()-1;rejects([&]{encodeResourceArchive(files,budget);},ErrorKind::Limit);budget=Limits{};budget.expandedBytes=1;rejects([&]{encodeResourceArchive(files,budget);},ErrorKind::Limit);}
 const auto manyBytes=load(dir/"zip64-many.zip");const auto many=archive(manyBytes);check(many.entries().size()==65536&&many.read("empty/65535",0).empty(),"ZIP64 directory count must not truncate at 16 bits");limits=Limits{};limits.maxEntries=65535;rejects([&]{archive(manyBytes,limits);},ErrorKind::Limit);
}
}
int wmain(int argc,wchar_t** argv) {
  try {
    check(argc==2,"Fixture directory argument required");const auto dir=std::filesystem::path(argv[1]);
    for(const auto name:{"legacy-0.zip","legacy-6.zip"}) {
      const auto bytes=load(dir/name);auto zip=archive(bytes);check(zip.entries().size()==4,"Entry count changed");
      auto rgba=decodeRgba(zip.read("layers/raw.rgba",16),"raw",2,2,16);
      check(rgba==std::vector<std::uint32_t>({0xff1e140a,0x0046505a,0x80030201,0xfcfdfeff}),"Raw RGBA/transparent RGB mismatch");
      auto edge=decodeRgba(zip.read("cels/edge.rgba.tiles",1000),"sparse-tiles-v1",130,66,130*66*4);
      check(edge.size()==130*66 && edge[65*130+129]==0xff050403 && edge[64*130+128]==0x0046505a && edge[0]==0,"Sparse edge tiles changed");
      auto empty=decodeRgba(zip.read("cels/empty.rgba.tiles",100),"sparse-tiles-v1",64,64,64*64*4);
      check(empty==std::vector<std::uint32_t>(64*64),"Empty sparse raster changed");
      rejects([&]{zip.read("absent",1024);},ErrorKind::Corrupt);
      rejects([&]{zip.read("layers/raw.rgba",15);},ErrorKind::Limit);
      Limits limit;limit.archiveBytes=1;rejects([&]{archive(bytes,limit);},ErrorKind::Limit);
      limit=Limits{};limit.expandedBytes=1;rejects([&]{archive(bytes,limit);},ErrorKind::Limit);
      auto truncated=bytes;truncated.resize(21);rejects([&]{archive(truncated);},ErrorKind::Corrupt);
      auto wrongHeader=bytes;wrongHeader[0]=0;auto invalid=archive(wrongHeader);
      rejects([&]{invalid.read("manifest.json",1024);},ErrorKind::Corrupt);
    }
    verifyZip64(dir);
    rejects([&]{decodeRgba({},"raw",0xffffffff,0xffffffff,100000);},ErrorKind::Limit);
    auto sparse=load(dir/"edge.tiles");
    rejects([&]{decodeRgba(sparse,"sparse-tiles-v1",131,66,100000);},ErrorKind::Corrupt);
    rejects([&]{decodeRgba(sparse,"sparse-tiles-v1",130,66,16);},ErrorKind::Limit);
    rejects([&]{decodeRgba(sparse,"unknown",130,66,100000);},ErrorKind::Unsupported);
    auto bad=sparse;put32(bad,36,0);rejects([&]{decodeRgba(bad,"sparse-tiles-v1",130,66,100000);},ErrorKind::Corrupt);
    bad=sparse;put16(bad,32,64);rejects([&]{decodeRgba(bad,"sparse-tiles-v1",130,66,100000);},ErrorKind::Corrupt);
    bad=sparse;bad.push_back(0);rejects([&]{decodeRgba(bad,"sparse-tiles-v1",130,66,100000);},ErrorKind::Corrupt);
    auto stored=load(dir/"legacy-0.zip");auto zip=archive(stored);const auto e=zip.entries().at("layers/raw.rgba");
    // Corrupt stored payload without changing directory metadata; CRC must catch it.
    auto corrupt=stored;const auto nameLength=corrupt[e.offset+26]+256*corrupt[e.offset+27];const auto extra=corrupt[e.offset+28]+256*corrupt[e.offset+29];corrupt[e.offset+30+nameLength+extra]^=1;
    auto invalid=archive(corrupt);rejects([&]{invalid.read("layers/raw.rgba",16);},ErrorKind::Corrupt);
    std::cout<<"Project ZIP32/ZIP64/RGBA legacy fixtures, 65536 entries and malformed ZIP64 bounds passed\n";return 0;
  } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
