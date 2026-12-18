// Host unit test for src/gui/pandory_cabinet.h:  g++ -std=c++11 -I../../src/gui cabinet_test.cpp && ./a.out
#include "pandory_cabinet.h"
#include <cstdio>
using namespace pandory;
static int fails=0;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)
static bool has(const Out*o,int n,int sc,bool d){ for(int i=0;i<n;i++) if(o[i].sc==sc&&o[i].down==d) return true; return false; }
int main(){
  Out o[8]; Action a; int n;
  { Cabinet c; // arrows give DOS key + joystick
    n=c.Key(K_LEFT,true,0,o,a); CHECK(n==2&&has(o,n,K_LEFT,true)&&has(o,n,SC_J0L,true));
    n=c.Key(K_LEFT,true,5,o,a); CHECK(n==0);              // repeat swallowed
    n=c.Key(K_LEFT,false,9,o,a); CHECK(n==2&&has(o,n,K_LEFT,false)&&has(o,n,SC_J0L,false)); }
  { Cabinet c; // plain A = joystick button; release matches
    n=c.Key(K_A,true,0,o,a); CHECK(n==1&&o[0].sc==SC_J0B0&&o[0].down);
    n=c.Key(K_A,false,10,o,a); CHECK(n==1&&o[0].sc==SC_J0B0&&!o[0].down); }
  { Cabinet c; // Start tap = Enter, released by Tick
    n=c.Key(K_1,true,0,o,a); CHECK(n==0);
    n=c.Key(K_1,false,100,o,a); CHECK(n==1&&o[0].sc==K_ENTER&&o[0].down);
    n=c.Tick(120,o,a); CHECK(n==0);
    n=c.Tick(170,o,a); CHECK(n==1&&o[0].sc==K_ENTER&&!o[0].down); }
  { Cabinet c; // Start 2 tap = Space
    c.Key(K_2,true,0,o,a); n=c.Key(K_2,false,50,o,a); CHECK(n==1&&o[0].sc==K_SPACE); }
  { Cabinet c; // hold Start: layer; A -> Y, and release stays Y even if Start released first
    c.Key(K_1,true,0,o,a); c.Tick(300,o,a);
    n=c.Key(K_A,true,310,o,a); CHECK(n==1&&o[0].sc==K_Y&&o[0].down);
    n=c.Key(K_1,false,400,o,a); CHECK(n==0);               // long hold: no Enter tap
    n=c.Key(K_A,false,410,o,a); CHECK(n==1&&o[0].sc==K_Y&&!o[0].down);
    n=c.Key(K_A,true,420,o,a); CHECK(o[0].sc==SC_J0B0); }
  { Cabinet c; // button right after Start (before hold timeout) still uses the layer
    c.Key(K_1,true,0,o,a); n=c.Key(K_D,true,50,o,a); CHECK(o[0].sc==K_LCTRL);
    n=c.Key(K_1,false,90,o,a); CHECK(n==0); }              // no tap after using the layer
  { Cabinet c; // chord tap -> GUI, nothing typed
    c.Key(K_1,true,0,o,a); c.Key(K_2,true,40,o,a);
    n=c.Key(K_1,false,300,o,a); CHECK(n==0&&a==ACT_NONE);
    n=c.Key(K_2,false,320,o,a); CHECK(n==0&&a==ACT_GUI); }
  { Cabinet c; // chord hold -> QUIT once, no GUI on release
    c.Key(K_1,true,0,o,a); c.Key(K_2,true,10,o,a);
    c.Tick(1000,o,a); CHECK(a==ACT_NONE);
    c.Tick(1600,o,a); CHECK(a==ACT_QUIT);
    c.Tick(1700,o,a); CHECK(a==ACT_NONE);
    c.Key(K_1,false,1800,o,a); c.Key(K_2,false,1810,o,a); CHECK(a==ACT_NONE); }
  { Cabinet c; // Select opens GUI on press
    n=c.Key(K_I,true,0,o,a); CHECK(n==0&&a==ACT_GUI);
    c.Key(K_I,false,5,o,a); n=c.Key(K_9,true,9,o,a); CHECK(a==ACT_GUI); }
  { Cabinet c; // typing mode: everything passes through, held keys released on toggle
    c.Key(K_A,true,0,o,a);
    n=c.Key(K_SCROLLLOCK,true,5,o,a); CHECK(c.Typing()&&n==1&&o[0].sc==SC_J0B0&&!o[0].down);
    CHECK(c.Key(K_A,true,9,o,a)==-1); CHECK(c.Key(K_1,true,9,o,a)==-1);
    c.Key(K_SCROLLLOCK,false,12,o,a); c.Key(K_INSERT,true,20,o,a); CHECK(!c.Typing());
    n=c.Key(K_A,true,30,o,a); CHECK(n==1&&o[0].sc==SC_J0B0); }
  { Cabinet c; // other keys pass through; P2
    CHECK(c.Key(K_SPACE,true,0,o,a)==-1);
    n=c.Key(K_PAGEUP,true,0,o,a); CHECK(n==1&&o[0].sc==SC_J1U);
    n=c.Key(K_K,true,0,o,a); CHECK(n==1&&o[0].sc==SC_J1B0); }
  { bool s; CHECK(Cabinet::UiKey(K_A,s)==K_ENTER&&!s); CHECK(Cabinet::UiKey(K_D,s)==K_TAB&&s); CHECK(Cabinet::UiKey(K_UP,s)==0); }
  printf(fails?"%d FAILED\n":"all ok\n",fails); return fails!=0;
}
