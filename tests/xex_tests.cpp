#include "nr360/xex.hpp"
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>
static void put32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v){
 b[p]=std::uint8_t(v>>24); b[p+1]=std::uint8_t(v>>16); b[p+2]=std::uint8_t(v>>8); b[p+3]=std::uint8_t(v);
}
static void put16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v){
 b[p]=std::uint8_t(v>>8); b[p+1]=std::uint8_t(v);
}
int main(){
 std::vector<std::uint8_t> bytes(104,0);
 put32(bytes,0,0x58455832u); put32(bytes,8,0x2000); put32(bytes,16,0x100); put32(bytes,20,1);
 put32(bytes,24,0x000103ffu); put32(bytes,28,32);
 put32(bytes,32,72); put32(bytes,36,16); put32(bytes,40,1);
 const std::string name="xboxkrnl.exe";
 for(std::size_t i=0;i<name.size();++i) bytes[44+i]=std::uint8_t(name[i]);
 const std::size_t lib=60;
 put32(bytes,lib,44); put32(bytes,lib+0x18,0x11223344);
 put32(bytes,lib+0x1c,0x00020001); put32(bytes,lib+0x20,0x00010000);
 put16(bytes,lib+0x24,0); put16(bytes,lib+0x26,1); put32(bytes,lib+0x28,0x12345678);
 const auto header=nr360::parse_xex2_header(bytes);
 assert(header.pe_data_offset==0x2000);
 const auto* imports=nr360::find_xex_optional_header(header,0x000103ffu);
 assert(imports && imports->value==32);
 const auto libraries=nr360::parse_xex2_import_libraries(bytes,header);
 assert(libraries.size()==1);
 assert(libraries[0].name=="xboxkrnl.exe");
 assert(libraries[0].id==0x11223344);
 assert(libraries[0].version==0x00020001);
 assert(libraries[0].minimum_version==0x00010000);
 assert(libraries[0].import_thunks.size()==1 && libraries[0].import_thunks[0]==0x12345678);
 bool rejected=false;
 try { auto bad=bytes; put32(bad,32,0xffffffffu); (void)nr360::parse_xex2_import_libraries(bad,header); }
 catch(const std::runtime_error&){rejected=true;}
 assert(rejected);
 rejected=false;
 try {
  auto bad=bytes;
  put32(bad,40,0xffffffffu);
  (void)nr360::parse_xex2_import_libraries(bad,header);
 } catch(const std::runtime_error&){rejected=true;}
 assert(rejected);
}
