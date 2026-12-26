#!/usr/bin/env python3
"""Exercise real console ownership transitions with an instrumented allocator."""
import os
from pathlib import Path
import subprocess
import tempfile
from integration_build import function
from repository import source_path

console = source_path("console.cc").read_text(encoding="utf-8")
src = r"""
#include <cstdio>
#include <cstring>
#include <cassert>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#ifdef LINE_MAX
#undef LINE_MAX
#endif
struct console_line {unsigned char *str;int type, readonly, disp_len, start_col;};
struct {int x,y;} Cursor;
enum {LINE_MAX=64, LINE_DISP_MAX=9, EDIT_LINE_MAX=2048, LINE_TYPE_INPUT=0,
      LINE_TYPE_OUTPUT=1, CONSOLE_SUCCEEDED=0,CONSOLE_MEM_ERR=-1,CONSOLE_ARG_ERR=-2,
      CONSOLE_NO_EVENT=-3, CONSOLE_NEW_LINE_SET=1, LOWER_CASE=0};
console_line *Line=nullptr;
unsigned char *Edit_Line=nullptr;
int console_changed=0, Start_Line=0, Last_Line=0, Case;
#define Current_Line (Start_Line + Cursor.y)
bool fail=false;
size_t bytes=0,peak=0;
std::map<void*,size_t> live;
void *console_malloc(unsigned n) {
  if(fail)return nullptr;
  size_t count=std::max(n,256u);
  auto p=new unsigned char[count];
  assert(live.emplace(p,count).second);
  bytes+=count;peak=std::max(bytes,peak);
  return p;
}
void console_free(void *p) {
  if(!p)return;
  assert(live.count(p));
  bytes-=live.at(p);
  live.erase(p);
  delete[] (unsigned char*)p;
}
void Console_Disp(){}
void Bdisp_PutDisp_DD(){}
void Console_FMenu_Init(){}
int Console_GetDispLen(const unsigned char *s){return (int)strlen((const char*)s);}
void Console_Output(const unsigned char*s){strcpy((char*)Edit_Line,(const char*)s);}
void run(const char*,int){Console_Output((const unsigned char*)"ok");}
"""
for sig in ["int Console_Init(", "int Console_NewLine(", "void Console_Insert_Line(", "int run_session("]:
    src+=function(console,sig)
src+=r"""
int main() {
  assert(!Console_Init());
  size_t stable=0;
  for(int i=0;i<4096;i++){
    sprintf((char*)Edit_Line,"x%d",i);
    assert(Console_NewLine(i%2,1)==CONSOLE_NEW_LINE_SET);
    assert(Current_Line==Last_Line && Line[Last_Line].str==Edit_Line);
    if(i==62)stable=bytes;
    if(i>=63) assert(std::string((char*)Line[0].str)=="x"+std::to_string(i-62));
  }
  printf("evictions=4033 stable=%zu final=%zu live=%zu peak=%zu\n",stable,bytes,live.size(),peak);
  fflush(stdout);
  if(bytes!=stable || live.size()!=LINE_MAX)return 12;
  auto first=Line[0].str;
  fail=true;strcpy((char*)Edit_Line,"retry");
  assert(Console_NewLine(0,1)==CONSOLE_MEM_ERR);
  assert(first==Line[0].str && Last_Line==63 && !strcmp((char*)Edit_Line,"retry"));
  assert(Line[Last_Line].str==Edit_Line);
  fail=false;assert(Console_NewLine(0,1)==1);
  run_session(2);
  assert(live.size()==size_t(Last_Line+1));
  run_session();
  assert(live.size()==size_t(Last_Line+1));
  assert(!Console_Init() && live.size()==1);
  fail=true;Console_Insert_Line();assert(Last_Line==0 && Line[0].str==Edit_Line);
  fail=false;Console_Insert_Line();assert(Last_Line==1 && Line[1].str==Edit_Line);
  assert(!Console_Init() && live.size()==1);
  console_free(Edit_Line);delete[] Line;assert(!bytes && live.empty());
  puts("PASS: failed insertion and append, replay, clear, exit");
}
"""
with tempfile.TemporaryDirectory(prefix="history-") as folder:
    base=Path(folder)
    (base/"history.cc").write_text(src,encoding="utf-8")
    exe=base/("history.exe" if os.name=="nt" else "history")
    subprocess.run([os.environ.get("CXX","c++"),"-std=gnu++11","-O1","history.cc","-o",str(exe)],cwd=base,check=True)
    subprocess.run([str(exe)],cwd=base,check=True,timeout=20)
