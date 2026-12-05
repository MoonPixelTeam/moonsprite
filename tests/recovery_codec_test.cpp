#include "recovery_codec.h"
#include "recovery_store.h"
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <roapi.h>
#include <future>
#include <iostream>
#include <string>
#include <vector>

namespace {
void check(bool yes, const char* why) {
  if (!yes) throw std::runtime_error(why);
}
void roundtrip(const moon::project::RecoveryRecord& record) {
  const auto decoded = moon::project::decodeRecoveryRecord(moon::project::encodeRecoveryRecord(record));
  check(record.id == decoded.id && record.name == decoded.name && record.updatedAt == decoded.updatedAt,
        "Recovery metadata roundtrip mismatch");
}
void concurrent() {
  const moon::project::RecoveryRecord record{"shared-origin", "中文并发 metadata", "42"};
  for (int wave = 0; wave < 24; ++wave) {
    std::promise<void> start;
    const auto ready = start.get_future().share();
    std::vector<std::future<void>> workers;
    for (int thread = 0; thread < 8; ++thread)
      workers.push_back(std::async(std::launch::async, [ready, record] {
        ready.get();
        for (int i = 0; i < 24; ++i) roundtrip(record);
        // A process MTA anchor must not leak a per-thread initialization count.
        const auto initialized = RoInitialize(RO_INIT_MULTITHREADED);
        if (SUCCEEDED(initialized)) RoUninitialize();
        check(initialized == S_OK, "Recovery codec leaked a thread apartment initialization");
      }));
    start.set_value();
    for (auto& worker : workers) worker.get();
  }
}
void discovery(const std::filesystem::path& root) {
  const auto directory=root/("metadata-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
  std::filesystem::create_directories(directory);
  const std::string original=R"({"id":"old-record","name":"Original name","updatedAt":"1700000000000","extra":{"version":2,"references":[null,true]}})";
  const auto metadata=directory/"old-record.json";
  {std::ofstream file(metadata,std::ios::binary);file<<original;}
  {std::ofstream file(directory/"old-record.moonsprite",std::ios::binary);file<<"owned opaque payload";}
  const auto rows=moon::project::listRecoveryRecords(directory);
  check(rows.size()==1&&rows.front().id=="old-record"&&rows.front().name=="Original name"&&rows.front().updatedAt=="1700000000000","Recovery discovery lost original metadata with extra fields");
  std::ifstream file(metadata,std::ios::binary);const std::string after(std::istreambuf_iterator<char>(file),{});
  check(after==original,"Recovery discovery rewrote unknown metadata");
}
void compatibility() {
  using namespace moon::project;
  roundtrip({"doc-1", "中文 工程", "1760000000000"});
  // Serde RecoveryRecord has no deny_unknown_fields: additional metadata
  // must not hide an otherwise readable legacy recovery description.
  for(const auto extra:{R"(,"future":true)",R"(,"future":{"nested":[1,null,"value"]})",R"(,"filePath":"C:/old/art.moonsprite","schemaVersion":2)"}){
    const auto record=decodeRecoveryRecord(std::string(R"({"id":"old-record","name":"Original name","updatedAt":"1700000000000")")+extra+"}");
    check(record.id=="old-record"&&record.name=="Original name"&&record.updatedAt=="1700000000000","Unknown metadata field changed required recovery fields");
  }
  for (auto id : {"../x", "a/b", "", "ok_id-1"})
    check(isSafeRecoveryId(id) == (std::string(id) == "ok_id-1"), "Recovery safe ID mismatch");
  for (auto bad : {R"({"id":"ok","name":12,"updatedAt":"1","future":true})",R"({"id":"ok","name":"n","future":true})","{}", "{broken", "{\"id\":\"../x\",\"name\":\"n\",\"updatedAt\":\"1\"}"}) {
    bool rejected = false;
    try { decodeRecoveryRecord(bad); } catch (const Error&) { rejected = true; }
    check(rejected, "Invalid recovery metadata accepted");
  }
}
}

int main(int argc, char** argv) {
  const bool sta = argc == 2 && std::string(argv[1]) == "--sta-parallel";
  struct Apartment {
    bool initialized = false;
    ~Apartment() { if (initialized) RoUninitialize(); }
  } root;
  try {
    if (sta) {
      const auto status = RoInitialize(RO_INIT_SINGLETHREADED);
      check(SUCCEEDED(status), "Cannot initialize STA regression fixture");
      root.initialized = true;
    }
    if(argc==3&&std::string(argv[1])=="--discovery"){compatibility();discovery(std::filesystem::u8path(argv[2]));std::cout<<"Recovery extra-field decode and unchanged disk discovery passed\n";return 0;}
    if (argc == 2) {
      check(sta || std::string(argv[1]) == "--parallel", "Unknown recovery codec test mode");
      concurrent();
    }
    compatibility();
    if (sta) {
      APTTYPE type;
      APTTYPEQUALIFIER qualifier;
      check(SUCCEEDED(CoGetApartmentType(&type, &qualifier)) &&
            (type == APTTYPE_STA || type == APTTYPE_MAINSTA),
            "Recovery codec changed or uninitialized its STA caller");
    }
    std::cout << (argc == 2 ? "4608 concurrent recovery metadata pairs and apartment ownership passed\n"
                           : "Legacy recovery metadata checks passed\n");
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
