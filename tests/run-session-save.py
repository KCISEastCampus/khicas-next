#!/usr/bin/env python3
"""Exercise the CG50 save paths and reader with an in-memory Bfile device."""

import os
from pathlib import Path
import subprocess
import tempfile

from integration_build import function
from repository import source_path

console = source_path("console.cc").read_text(encoding="utf-8")
main = source_path("main.cc").read_text(encoding="utf-8")
editor = source_path("textGUI.cpp").read_text(encoding="utf-8")
header = source_path("textGUI.hpp").read_text(encoding="utf-8")

source = r"""
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#ifdef NDEBUG
#error Assertions must be enabled
#endif
using std::string;
namespace ustl = std;
namespace giac {
  int cleared=0;
  void clear_context(int){++cleared;}
  struct gen {
    int type = 1;
    std::vector<gen> * _VECTptr = nullptr;
    string value;
    string print(int) const { return value; }
  };
  std::vector<gen> vars(1);
  const int _VECT = 1, context0 = 0;
  gen _VARS(int, int) { gen g; g._VECTptr = &vars; return g; }
  string print_INT_(int i) { return std::to_string(i); }
  string remove_extension(string s) { return s.substr(0, s.rfind('.')); }
  bool angle_radian(int) { return true; }
  void angle_radian(bool, int) {}
}
using namespace giac;
const int MAX_FILENAME_SIZE=270, READWRITE=3, READ=0, CREATEMODE_FILE=1;
const int KEY_CTRL_F1=1, KEY_CTRL_F6=6, CURSOR_DOWN=2, LINE_TYPE_INPUT=0;
const int max_lines_saved=64;
#undef LINE_MAX
const int LINE_MAX=64, EDIT_LINE_MAX=2048, MAX_TEXTVIEWER_FILESIZE=65536, LINE_TYPE_OUTPUT=1;
const int CONSOLE_NEW_LINE_SET=1, CONSOLE_MEM_ERR=-1, CONSOLE_SUCCEEDED=0;
int shortRead=0, forcedSize=0;
bool is_wchar(unsigned char ch) { return ch==0xe5; }
int lang=0, contextptr=0, xcas_python_eval=0, mode=0, syntax=0, dconsole_mode=0;
int console_changed=0, Last_Line=0, Current_Line=0, qr=0, errors=0, answer=KEY_CTRL_F1;
int cpu_speed=0;
const string root="\\\\fls0\\", session=root+"session.xw", script=root+"notes.py";
char session_filename[MAX_FILENAME_SIZE+1]="session";
struct textArea {
  bool changed=false, editable=true, gr=false;
  string filename, elements;
  int clipline=0, python=0, y=0, line=0, pos=0;
} area, *edptr=&area;
struct console_line {
  unsigned char * str=nullptr;
  unsigned short start_col=0;
  unsigned char type=0, readonly=0;
} rows[64], *Line=rows;
string restored, lines[64], *xcas_sheetptr=nullptr;
string print_tableur(string s,int) {return s;}
bool withsqrt(int) {return true;}
int &xcas_mode(int) {return syntax;}
int &python_compat(int) {return mode;}
void python_compat(int m,int) {mode=m;}
bool try_parse_i(int) {return true;}
void try_parse_i(bool,int) {}
void do_run(char *s,gen&,gen&) {restored=s;}
void add(textArea *p,const char *s) {p->elements=s;}
void check_parse(const string&,int) {}
string merge_area(const string &s) {return s;}
int Console_Init() { for(auto &r:rows) r=console_line(); Current_Line=0; return 0; }
void Console_Clear_EditLine() {}
void Console_MoveCursor(int) {++Current_Line;}
int Console_Input(const unsigned char *s) {lines[Current_Line]=(const char*)s;return 0;}
int Console_NewLine(int,int) {++Current_Line;return 1;}
void Console_FMenu_Init() {}
int confirm(const char*,const char*) {return answer;}
void print_msg12(const char*,const char*) {++errors;}
void OS_InnerWait_ms(int) {}
void DefineStatusMessage(char*,int,int,int) {}
void DisplayStatusArea() {}
void Bdisp_PutDisp_DD() {}
void clear_abort() {}
void clock_set_speed(int) {}
void QRdisp(const char*) {++qr;}
bool save_session();

enum Fault { None, Open, Create, Reopen, Full, Short, Close };
Fault fault;
std::map<string,string> disk;
string name, target;
int opens, closes, writes, failPart, position, createdSize;
bool active;
void Bfile_StrToName_ncpy(unsigned short*,const unsigned char* s,int) {name=(const char*)s;}
int Bfile_OpenFile_OS(unsigned short*,int) {
  assert(!active);
  ++opens;
  if ((name==target && (fault==Open || fault==Reopen)) || !disk.count(name))
    return -1;
  active=true;
  position=0;
  return 7;
}
int Bfile_CreateEntry_OS(unsigned short*,int,int *size) {
  if (disk.count(name) || (name==target && fault==Create)) return -1;
  createdSize=*size;
  disk[name].resize(*size);
  return 0;
}
int Bfile_WriteFile_OS(int h,const void* data,int n) {
  assert(active && h==7 && n>0);
  if (name==target && ++writes==failPart) {
    if (fault==Full) return -8;
    if (fault==Short) --n;
  }
  disk[name].replace(position,n,(const char*)data,n);
  position+=n;
  return position;
}
int Bfile_GetFileSize_OS(int) {return forcedSize ? forcedSize : int(disk[name].size());}
int Bfile_ReadFile_OS(int h,void *data,int n,int pos) {
  assert(active && h==7 && pos==-1);
  if (shortRead) return n-1;
  if (size_t(position+n)>disk[name].size()) return -1;
  memcpy(data,disk[name].data()+position,n);
  position+=n;
  return n;
}
int Bfile_CloseFile_OS(int h) {
  assert(active && h==7);
  active=false;
  ++closes;
  return name==target && fault==Close ? -1 : 0;
}
"""
source += header[header.index("struct storage_part {"):header.index("bool write_storage_file(")]
for unit, signature in [
    (main, "string remove_path0("),
    (main, "string khicas_state()"),
    (editor, "bool write_storage_file("),
    (editor, "void report_save_error("),
    (editor, "bool save_script("),
    (editor, "int check_leave("),
    (console, "string replace_html5("),
    (console, "bool save_console_state_smem("),
    (console, "static bool session_layout("),
    (console, "bool load_console_state_smem("),
    (main, "static bool write_session_file("),
    (main, "bool save("),
    (main, "bool save_session("),
    (main, "static bool MENU_save("),
    (main, "void quit_handler("),
]:
    source += function(unit, signature)

source += r"""
unsigned char input[]="a:=7", output[]="one\x9c" "two";
void reset(Fault f, int part=1, const string &path=session) {
  assert(!active);
  disk.clear();
  fault=f;
  target=path;
  writes=closes=opens=qr=errors=createdSize=0;
  failPart=part;
  answer=KEY_CTRL_F1;
  strcpy(session_filename,"session");
  vars[0].value="a:=7";
  mode=1;
  xcas_sheetptr=nullptr;
  edptr=&area;
  area.filename=script;
  area.elements="print(7)\n";
  area.changed=true;
  rows[0].str=input; rows[0].type=0; rows[0].start_col=2;
  rows[1].str=output; rows[1].type=1;
  Last_Line=1;
  console_changed=1;
  if (f==Open) disk[path]="unavailable";
}
void retry() {
  assert(!active && console_changed && area.changed);
  assert(area.elements=="print(7)\n" && rows[1].str==output && output[3]==0x9c);
  fault=None;
  assert(MENU_save());
  assert(!active && !console_changed && !area.changed);
  assert(disk[script]==string("print(7)\n\0\0",11));
  assert(disk[session].size()>=2 && disk[session].substr(disk[session].size()-2)==string(2,0));
  area.elements.clear();
  restored.clear();
  assert(load_console_state_smem(session.c_str()));
  assert(restored.find("//\na:=7:;python_compat(1);")==0);
  assert(area.elements=="print(7)\n");
  assert(Current_Line==2 && lines[0]=="a:=7" && lines[1]=="one\ntwo");
  assert(rows[0].start_col==2 && rows[1].type==1 && rows[1].readonly==1);
}
void invalid(const string &bytes) {
  reset(None);
  disk[session]=bytes;
  restored="live";lines[0]="current";auto count=cleared;
  assert(!load_console_state_smem(session.c_str()));
  assert(!active && errors==1 && count==cleared && restored=="live");
  assert(area.changed && area.elements=="print(7)\n" && console_changed);
  assert(rows[0].str==input && lines[0]=="current" && string(session_filename)=="session");
  shortRead=forcedSize=0;
}
int main() {
  reset(None); assert(save_session());
  string good=disk[session];
  int state,scriptLength;
  memcpy(&state,good.data(),4);
  memcpy(&scriptLength,good.data()+4+state,4);
  int history=state+scriptLength+8;
  for(size_t i=0;i<good.size();++i) invalid(good.substr(0,i));
  for(int value : {-1,0x7fffffff}) {
    for(int pos : {0,4+state}) {
      auto bad=good;memcpy(&bad[pos],&value,4);invalid(bad);
    }
    forcedSize=value;invalid(good);
  }
  for(int pos : {history,history+2,history+4,history+5}) {
    auto bad=good;bad[pos]=bad[pos+1]=char(255);invalid(bad);
  }
  {auto bad=good;bad[history+6+3]=char(0xe5);invalid(bad);}
  shortRead=1;invalid(good);
  reset(None);disk[session]=good;fault=Close;
  int prior=cleared;assert(!load_console_state_smem(session.c_str()) && cleared==prior && !active);
  reset(None);edptr=nullptr;assert(save_session());edptr=&area;
  assert(load_console_state_smem(session.c_str()) && area.elements.empty());
  reset(None);disk[session]=good+"unused tail";
  assert(load_console_state_smem(session.c_str()) && Current_Line==2 && lines[1]=="one\ntwo");
  puts("PASS: truncated session at every byte, section bounds, short reads, close, empty script and legacy tail");
  for (Fault f:{Open,Create,Reopen,Close}) {
    reset(f);
    assert(!MENU_save() && errors==1 && !qr);
    assert(closes==(f==Close?1:0));
    if (f==Open) assert(disk[session]=="unavailable");
    retry();
  }
  for (Fault f:{Full,Short}) for(int p=1;p<=5;++p) {
    reset(f,p);
    assert(!save_session() && closes==1 && writes==p && errors==1);
    retry();
  }
  for (Fault f:{Open,Create,Reopen,Short,Full,Close}) {
    reset(f,2,script);
    assert(!MENU_save() && errors==1);
    retry();
  }
  reset(Short,3,root+"lesson.xw");
  strcpy(session_filename,"lesson");
  assert(!save_session() && !qr && !disk.count(session));
  retry();
  reset(Close);
  strcpy(session_filename,"lesson");
  assert(!save_session() && qr==1 && disk.count(root+"lesson.xw"));
  retry();
  reset(Close,1,root+"other.xw");
  assert(!save("other") && !qr);
  assert(console_changed && area.changed && area.filename==script);
  fault=None;
  assert(save("other") && qr==1 && !console_changed && !area.changed);
  reset(None);
  vars[0].value=string(8200,'x');
  assert(!save_session() && mode==1 && opens==0 && console_changed && area.changed);
  vars[0].value="a:=7";
  string sheet(8200,'x');
  xcas_sheetptr=&sheet;
  assert(!save_session() && opens==0 && console_changed);
  xcas_sheetptr=nullptr;
  retry();
  reset(None);
  edptr=nullptr;
  assert(save_session() && closes==1 && writes==4 && createdSize==int(disk[session].size()));
  assert(!console_changed);
  reset(None);
  area.filename=root+"temp.py";
  assert(!MENU_save() && area.changed && console_changed);
  reset(Short,2,root+"lastprg.py");
  answer=KEY_CTRL_F6;
  assert(!save_session() && console_changed && area.changed && !active);
  reset(Close);
  answer=KEY_CTRL_F6;
  quit_handler();
  assert(console_changed && area.changed && !active);
  puts("PASS: CG50 session and editor errors, retry, exact writes, menu, save-as and reader round trip");
}
"""
with tempfile.TemporaryDirectory(prefix="khicas-session-") as tmp:
    base = Path(tmp)
    unit = base / "session.cc"
    unit.write_text(source, encoding="utf-8")
    exe = base / ("session.exe" if os.name == "nt" else "session")
    subprocess.run(
        [os.environ.get("CXX", "c++"), "-std=gnu++11", "-O1", str(unit), "-o", str(exe)],
        check=True,
        cwd=base,
    )
    subprocess.run([str(exe)], check=True, timeout=20, cwd=base)
