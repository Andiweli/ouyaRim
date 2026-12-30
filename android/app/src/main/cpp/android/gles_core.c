/* Context, programs, state cache and the frame. */
#include "gles.h"
#include "osk_native.h"

#include <EGL/egl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

GlState g_gl;

int gfx_bench_screenshot(const char *path);
static EGLDisplay s_dpy;
static EGLConfig s_cfg;
static EGLContext s_ctx;
static EGLSurface s_surf;
static ANativeWindow *s_win;
static unsigned s_win_gen;

static u64 now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000u + (u64)t.tv_nsec / 1000u;
}

/* ---- shaders ---- */
static const char k_vs_head[] =
    "attribute vec4 aPos;attribute vec4 aNrm;attribute vec2 aUv;attribute vec4 aCol;attribute vec4 aWt;attribute vec4 aBone;\n"
    "uniform vec4 uF[18];\n"
    "#ifdef FOLD\nuniform vec4 uD[16];\n" /* one compact block a draw: long command streams stall the driver */
    "#define mUV uD[8]\n#define mPA uD[9]\n#define mAL uD[11].a\n#ifdef BATCH\n#define SUNC (uD[11].rgb*aNrm.w)\n#else\n#define SUNC uD[11].rgb\n#endif\n#define mSC uD[12]\n#define mBI uD[13]\n#define mSP uD[14]\n"
    "#define TIME uD[4].w\n#else\nuniform vec4 uD[8];uniform vec4 uMt[8];\n"
    "#define mUV uMt[5]\n#define mPA uMt[4]\n#define mAL uMt[2].a\n#ifdef BATCH\n#define SUNC (uF[0].rgb*max(aNrm.w,0.0))\n#else\n#define SUNC (uF[0].rgb*uD[4].w)\n#endif\n#define mSC uMt[0]\n#define mBI uMt[1]\n#define mSP uMt[3]\n"
    "#define TIME uF[5].x\n#endif\n"
    "#define SUN uF[0].rgb\n"
    "vec4 clipp(vec3 p){vec4 q=vec4(p,1.0);return vec4(dot(uD[0],q),dot(uD[1],q),dot(uD[2],q),dot(uD[3],q));}\n"
    "vec4 outp(vec4 c){return vec4(c.xy,2.0*c.z-c.w,c.w);}\n"
    "vec4 fogv(vec4 c){float d=length(c.xyz);float f=min(pow(clamp(d*uF[3].y-uF[3].x,1e-5,1.0),uF[3].z),uF[3].w);"
    "f=mix(f,1.0,min(d*uF[1].w,uF[2].w));return vec4(mix(uF[1].rgb,uF[2].rgb,f)*f+uF[4].rgb,uF[4].w*(1.0-f));}\n"
    "vec3 ambv(vec3 n){vec4 q=vec4(n,1.0);return vec3(dot(uD[5],q),dot(uD[6],q),dot(uD[7],q));}\n";
static const char k_fs_head[] =
    "precision mediump float;\n"
    "uniform vec4 uV;\n"
    "vec3 grd(vec3 c){return c+uV.rgb*dot(c,vec3(0.2125,0.7154,0.0721));}\n";

static const char k_lit_vs[] =
    "#ifdef FALLOFF\nvarying vec4 vU4;varying vec4 vL;varying vec4 vF4;\n#define vUv vU4.xy\n#define vFg vF4.rgb\n" /* PF_SNOWPX: no varying more than without, each one slows the many vertices of the mountains */
    "#else\nvarying vec2 vUv;varying vec4 vL;varying vec3 vFg;\n#endif\n"
    "#ifdef AT\nvarying float vRef;\n#endif\n"
    "#ifdef TINT\nvarying vec3 vTi;uniform vec4 uTint;\n#endif\n"
    "#ifdef SKIN\n#ifndef NB\n#define NB 192\n#endif\nuniform vec4 uB[NB];\n#endif\n"
    "#ifdef PLN\nuniform vec4 uL[PLN*2];uniform vec4 uUp;\n#endif\n"
    "#ifdef HAIR\nuniform vec4 uTint;\n#endif\n"
    "#ifdef GLOW\nvarying vec3 vG;\n#endif\n"
    "#ifdef SNOW\nuniform vec4 uSn;\n#endif\n"
    "#if defined(SNOW)||defined(PALC)\nuniform vec4 uEd[2];\n#endif\n#ifdef PALC\nuniform vec4 uEye;\n#endif\n"
    "#ifdef CUT\nvarying vec2 vCell;varying vec4 vRows;uniform vec4 uCut;uniform vec4 uRows;\n#endif\n"
    "#ifdef FAR\n#define FOG(c) vec4(uF[4].rgb*0.0,uF[4].w)\n#else\n#define FOG fogv\n#endif\n"
    "void main(){\n"
    "#ifdef BATCH\nvec3 p=aPos.xyz;\n#else\nvec3 p=aPos.xyz*mSC.xyz+mBI.xyz;\n#endif\nvec3 n=aNrm.xyz;\n"
    "#ifdef SKIN\n"
    "ivec4 b=ivec4(aBone)*3;\n"
    "vec4 r0=uB[b.x]*aWt.x+uB[b.y]*aWt.y+uB[b.z]*aWt.z+uB[b.w]*aWt.w;\n"
    "vec4 r1=uB[b.x+1]*aWt.x+uB[b.y+1]*aWt.y+uB[b.z+1]*aWt.z+uB[b.w+1]*aWt.w;\n"
    "vec4 r2=uB[b.x+2]*aWt.x+uB[b.y+2]*aWt.y+uB[b.z+2]*aWt.z+uB[b.w+2]*aWt.w;\n"
    "vec4 q=vec4(p,1.0);p=vec3(dot(r0,q),dot(r1,q),dot(r2,q));n=normalize(vec3(dot(r0.xyz,n),dot(r1.xyz,n),dot(r2.xyz,n)));\n"
    "#endif\n"
    "#ifdef TREE\n"
    "vec2 w=abs(fract(TIME*vec2(0.1,0.25)+(p.x+p.y+p.z)+0.5)*2.0-1.0);w=w*w*(3.0-2.0*w);\n"
    "p+=n*((w.x+w.y*0.1)*mPA.y*aCol.a);\n"
    "#endif\n"
    "#if defined(FOLD)&&!defined(SKIN)&&!defined(TREE)\ngl_Position=vec4(dot(uD[0],aPos),dot(uD[1],aPos),dot(uD[2],aPos),dot(uD[3],aPos));\n"
    "#elif defined(FOLD)\nvec4 c=clipp(p);gl_Position=c;\n#else\nvec4 c=clipp(p);gl_Position=outp(c);\n#endif\n"
    "#ifdef FAR\ngl_Position=c.xyww;\n#endif\n"
    "#ifdef CUT\nvCell=p.xy*uCut.x+uCut.yz;vRows=uRows;\n#endif\n"
    "vUv=aUv*mUV.xy+mUV.zw;\n"
    "float nl=dot(n,uD[4].xyz);float s=clamp(nl,0.0,1.0);vec3 am=ambv(n);\n"
    "#if defined(BATCH)&&defined(FOLD)\n#define FA fg.a\nfloat fd=length(gl_Position.xyz);vec4 fg=((uD[15]*fd+uD[13])*fd+uD[12])*fd+uD[10];\n" /* a cubic for the batch's distances */
    "#elif defined(LINFOG)\n#define FA fg.a\nvec4 fg=uD[10]+uD[15]*length(gl_Position.xyz);\n#elif defined(FOLD)\n#define FA 1.0\n#define fg uD[10]\n#else\n#define FA fg.a\nvec4 fg=FOG(c);\n#endif\n"
    "#ifdef FALLOFF\n"
    "vec3 sl=am+SUNC*(s*0.7+0.17);s*=0.83-0.7*aCol.a;vec2 up=vec2(-sqrt(max(1.0-n.z*n.z,0.0)),n.z)*4.0;"
    "vU4.zw=up*2.0;vF4.a=(aCol.a*2.5-1.489+mPA.y)*4.0+0.5-up.x-up.y;\n"
    "#elif defined(LODSNOW)\n"
    "float sw=clamp(n.z*1.1+aCol.a*2.9-1.26,0.0,0.88);vec3 sl=am+SUNC*(s*0.7+0.17);s*=0.83-0.38*sw;\n"
    "#endif\n"
    "vec3 sun=SUNC*s;\n"
    "#ifdef TREE\n"
    "vec2 f=vec2(clamp((nl+mPA.z)/(1.0+mPA.z),0.0,1.0),s);f=f*f*(3.0-2.0*f);sun+=SUNC*mSP.rgb*clamp(f.x-f.y,0.0,1.0);\n"
    "#endif\n"
    "#ifdef PALC\n" /* PF_EDGE */
    "vec3 ev=normalize(uEye.xyz-p);float ep=mPA.y-1.0;vec2 ef=vec2(clamp((nl+mPA.z)/(1.0+mPA.z),0.0,1.0),s);ef=ef*ef*(3.0-2.0*ef);"
    "float er=ep>0.0?pow(1.0001-clamp(dot(n,ev),0.0,1.0),ep)*clamp(-dot(ev,uD[4].xyz),0.0,1.0):0.0;"
    "sun+=SUNC*(uEd[0].rgb*(clamp(ef.x-ef.y,0.0,1.0)+er)+uEd[1].rgb*clamp(-nl,0.0,1.0));\n"
    "#endif\n"
    "vec3 li=am+sun;\n"
    "#ifdef PLN\n"
    "for(int i=0;i<PLN;i++){vec4 a=uL[i*2];vec4 k=uL[i*2+1];vec3 d=a.xyz-p;float d2=dot(d,d);vec3 l=d*inversesqrt(d2+1e-6);"
    "li+=k.rgb*(clamp(1.0-d2*a.w*a.w,0.0,1.0)*clamp(dot(n,l),0.0,1.0)*max(k.w,clamp(dot(l,uUp.xyz)*2.0,0.0,1.0)));}\n"
    "#endif\n"
    "#ifdef GLOW\nvG=uMt[2].rgb*aCol.rgb*FA;\n#elif !defined(FOLD)\nli+=uMt[2].rgb;\n#endif\n"
    "#ifdef HAIR\nvec3 vc=mix(vec3(1.0),uTint.rgb,aCol.g);\n#else\nvec3 vc=aCol.rgb;\n#endif\n"
    "vec3 kk=vc*FA;\n"
    "#ifdef NOVA\nfloat al=mAL;\n#else\nfloat al=aCol.a*mAL;\n#endif\n"
    "#ifdef TREE\nal=mAL*clamp(aCol.a+mPA.w,0.0,1.0)*clamp(gl_Position.w/16.0-1.0,0.0,1.0);\n#endif\n"
    "vFg=fg.rgb;\n"
    "#ifdef SNOW\n"
    "float sw=clamp((dot(n,uSn.xyz)*aCol.a+uSn.w)*0.3+0.25,0.0,0.88);kk*=mix(vec3(1.0),uEd[0].rgb,sw);vFg+=li*vec3(0.445,0.483,0.525)*kk*sw;kk*=1.0-sw;\n"
    "#endif\n"
    "#ifdef FALLOFF\nal=dot(sl*kk,vec3(0.3333));\n#elif defined(LODSNOW)\nvFg+=sl*mSP.rgb*kk*sw;kk*=1.0-sw;\n#endif\n"
    "#ifdef AT\nvRef=mPA.x;\n#endif\n#ifdef TINT\nvTi=2.0*uTint.rgb;\n#endif\n"
    "vL=vec4(li*kk,al);}\n";
/* PF_SHADE: the same with the shadows of things (gles_shade.c). uQ turns a place into where its ray of the sun is in the plan, and
 * how high it is there; the higher the plan is than that, the darker. What the sun's light loses there goes off all the light, by
 * its share in it: one read and one factor. uQ[3]: how dark at most, how far away. Changed here and not above, so that the texts
 * of all the others stay as they are. */
typedef struct TextEdit { const char *at, *with; } TextEdit;
#define SHADE_VS "varying vec4 vQ;uniform vec4 uQ[4];\nvoid main()"
#define SHADE_AT(sun) "vec4 qv=vec4(p+n*16.0,1.0);vQ=vec4(dot(uQ[0],qv),dot(uQ[1],qv),dot(uQ[2],qv),clamp((uQ[3].y-gl_Position.w)*uQ[3].z,0.0,1.0)*uQ[3].x*dot(" sun ",vec3(1.0))/(dot(li,vec3(1.0))+0.001));"
#define SHADE_FS "varying vec4 vQ;uniform sampler2D uT5;uniform vec4 uQp;\nfloat sunny(){return 1.0-clamp(texture2D(uT5,vQ.xy).r*uQp.x-vQ.z,0.0,1.0)*vQ.w;}\nvoid main()"
static const TextEdit k_shade_vs[] = { /* the land */
    {"void main()", SHADE_VS},
    {"vL=li*aCol.rgb*fg.a;", SHADE_AT("SUN*(clamp(dot(n,uD[4].xyz),0.0,1.0)*uD[4].w)") "vL=li*aCol.rgb*fg.a;"}};
static const TextEdit k_shade_fs[] = {
    {"void main()", SHADE_FS},
    {"c*vL+vFg", "c*vL*sunny()+vFg"}};
static const TextEdit k_shade_lit_vs[] = { /* things */
    {"void main()", "\n#ifdef SNOW\nvarying vec3 vSf;\n#endif\n" SHADE_VS},
    {"vFg+=li*vec3(0.445", "vSf=li*vec3(0.445"},
    {"vL=vec4(li*kk,al);", SHADE_AT("sun") "vL=vec4(li*kk,al);"}};
static const TextEdit k_shade_lit_fs[] = {
    {"void main()", "\n#ifdef SNOW\nvarying vec3 vSf;\n#endif\n" SHADE_FS},
    {"vec3 c=t.rgb*vL.rgb+vFg;", "\n#ifdef SNOW\nvec3 c=(t.rgb*vL.rgb+vSf)*sunny()+vFg;\n#else\nvec3 c=t.rgb*vL.rgb*sunny()+vFg;\n#endif"}};
/* PF_SNOWPX with holes: its vL.a is the light on the snow, not how solid the thing is */
static const TextEdit k_snow_cut_fs[] = {{"float a=t.a*vL.a;", "float a=t.a;"}};
/* PF_FLOW: where the water is in its bed, not where in the world */
static const TextEdit k_flow_vs[] = {{"vec4(w.xy*uMt[5].x+uOff.xy,w.xy*uMt[5].y+uOff.zw)", "vec4(aUv*uMt[5].x+uOff.xy,aUv*uMt[5].y+uOff.zw)"}};
static const char *edited(char *out, size_t cap, const char *in, const TextEdit *e, u32 n) {
    if (in != out) snprintf(out, cap, "%s", in);
    for (u32 i = 0; i < n; i++) {
        char *const at = strstr(out, e[i].at);
        const size_t was = strlen(e[i].at), now = strlen(e[i].with);
        if (!at || strlen(out) + now >= cap) continue;
        memmove(at + now, at + was, strlen(at + was) + 1);
        memcpy(at, e[i].with, now);
    }
    return out;
}

static const char k_cut_fs[] =
    "#ifdef CUT\nvarying vec2 vCell;varying vec4 vRows;\n"
    "void cut(){vec2 q=clamp(floor(vCell),0.0,3.0);float r=q.y<1.0?vRows.x:q.y<2.0?vRows.y:q.y<3.0?vRows.z:vRows.w;"
    "float k=q.x<1.0?1.0:q.x<2.0?0.5:q.x<3.0?0.25:0.125;if(fract(floor(r*k+0.01)*0.5)>0.25)discard;}\n#endif\n";
static const char k_lit_fs[] =
    "varying vec4 vL;uniform sampler2D uT0;\n"
    "#ifdef FALLOFF\nvarying vec4 vU4;varying vec4 vF4;uniform sampler2D uT1;uniform vec4 uX;\n#define vUv vU4.xy\n#define vFg vF4.rgb\n#else\nvarying vec2 vUv;varying vec3 vFg;\n#endif\n"
    "#ifdef GLOW\nvarying vec3 vG;uniform sampler2D uT1;\n#endif\n"
    "#ifdef FACE\nuniform sampler2D uT1;\n#endif\n"
    "#ifdef DETAIL\nuniform sampler2D uT2;\n#endif\n"
    "#ifdef TINT\nvarying vec3 vTi;\n#endif\n"
    "#ifdef AT\nvarying float vRef;\n#endif\n"
    "#ifdef HOLES\nuniform sampler2D uT3;uniform vec4 uX;\n#endif\n"
    "void main(){\n"
    "#ifdef CUT\ncut();\n#endif\n"
    "vec4 t=texture2D(uT0,vUv);float a=t.a*vL.a;\n"
    "#ifdef AT\nif(a<=vRef)discard;\n#endif\n"
    "#ifdef HOLES\nif(texture2D(uT3,vUv).a>uX.x)discard;\n#endif\n"
    "#ifdef TINT\nt.rgb*=t.rgb+vTi*(1.0-t.rgb);\n#endif\n"
    "#ifdef FACE\nt.rgb*=t.rgb+2.0*texture2D(uT1,vUv).rgb*(1.0-t.rgb);\n#endif\n"
    "#ifdef DETAIL\nt.rgb*=3.984375*(texture2D(uT2,vUv).rgb+vec3(0.0039,0.0,0.0039));\n#endif\n"
    "#ifdef FALLOFF\nvec3 c=mix(t.rgb*vL.rgb,uX.rgb*vL.a,clamp(dot(texture2D(uT1,vUv).gb,vU4.zw)+vF4.a,0.0,1.0))+vFg;\n#else\nvec3 c=t.rgb*vL.rgb+vFg;\n#endif\n"
    "#ifdef GLOW\nc+=t.rgb*texture2D(uT1,vUv).rgb*vG;\n#endif\n"
    "gl_FragColor=vec4(grd(c),a);}\n";

static const char k_land_vs[] = /* distant land: model-space normals per pixel */
    "varying vec2 vUv;varying vec4 vA;varying vec3 vS;varying vec3 vFg;\n"
    "#ifdef CUT\nvarying vec2 vCell;varying vec4 vRows;uniform vec4 uCut;uniform vec4 uRows;\n#endif\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec4 c=clipp(p);gl_Position=outp(c);\n"
    "#ifdef CUT\nvCell=p.xy*uCut.x+uCut.yz;vRows=uRows;\n#endif\n"
    "vUv=aUv*uMt[5].xy+uMt[5].zw;vec4 fg=fogv(c);vec3 k=aCol.rgb*fg.a;\n"
    "vA=vec4((ambv(aNrm.xyz)*uF[16].x-2.0*uF[16].y)*k,uF[16].y*fg.a);vS=SUN*(uF[16].x*uD[4].w)*k;vFg=fg.rgb;}\n";
static const char k_land_fs[] = /* texel n: x east, y up, z north; stored 0..1 (vA already has the -slope of the unpacking) */
    "varying vec2 vUv;varying vec4 vA;varying vec3 vS;varying vec3 vFg;uniform sampler2D uT0;uniform sampler2D uT1;uniform vec4 uSun;\n"
    "void main(){\n#ifdef CUT\ncut();\n#endif\n"
    "vec3 d=texture2D(uT0,vUv).rgb;vec3 n=texture2D(uT1,vUv).rgb;float s=clamp(dot(n,uSun.xyz)+uSun.w,0.0,1.0);\n"
    "gl_FragColor=vec4(grd(d*(vA.rgb+2.0*vA.a*n.g+vS*s)+vFg),1.0);}\n";

static const char k_terrain_vs[] =
    "varying vec2 vUv;varying vec3 vL;varying vec3 vFg;varying vec4 vW;\n"
    "#ifdef PLN\nuniform vec4 uL[PLN*2];uniform vec4 uUp;\n#endif\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec3 n=aNrm.xyz;vec4 c=clipp(p);gl_Position=outp(c);\n"
    "vUv=aPos.xy*uMt[6].xz+uMt[6].yw;vec4 fg=fogv(c);\n"
    "vec3 li=ambv(n)+SUN*(clamp(dot(n,uD[4].xyz),0.0,1.0)*uD[4].w);\n"
    "#ifdef PLN\n"
    "for(int i=0;i<PLN;i++){vec4 a=uL[i*2];vec4 k=uL[i*2+1];vec3 d=a.xyz-p;float d2=dot(d,d);vec3 l=d*inversesqrt(d2+1e-6);"
    "li+=k.rgb*(clamp(1.0-d2*a.w*a.w,0.0,1.0)*clamp(dot(n,l),0.0,1.0)*max(k.w,clamp(dot(l,uUp.xyz)*2.0,0.0,1.0)));}\n"
    "#endif\n"
    "vL=li*aCol.rgb*fg.a;vFg=fg.rgb;vW=aWt;}\n";
static const char k_terrain_fs[] =
    "varying vec2 vUv;varying vec3 vL;varying vec3 vFg;varying vec4 vW;uniform sampler2D uT0;uniform sampler2D uT1;uniform sampler2D uT2;"
    "uniform sampler2D uT3;uniform sampler2D uT4;\n"
    "void main(){lowp vec3 b=texture2D(uT0,vUv).rgb;\n"
    "#if LAYERS==1\nvec3 c=b;\n#else\n"
    "lowp vec4 w=vW;vec3 c=b*(1.0-(w.x\n"
    "#if LAYERS>2\n+w.y\n#endif\n#if LAYERS>3\n+w.z\n#endif\n#if LAYERS>4\n+w.w\n#endif\n"
    "))+texture2D(uT1,vUv).rgb*w.x\n"
    "#if LAYERS>2\n+texture2D(uT2,vUv).rgb*w.y\n#endif\n"
    "#if LAYERS>3\n+texture2D(uT3,vUv).rgb*w.z\n#endif\n"
    "#if LAYERS>4\n+texture2D(uT4,vUv).rgb*w.w\n#endif\n;\n#endif\n"
    "gl_FragColor=vec4(grd(c*vL+vFg),1.0);}\n";

/* tree billboards and grass: world matrix rows in uW (camera-relative), uD holds the world -> clip rows */
static const char k_treelod_vs[] =
    "varying vec2 vUv;varying vec4 vL;varying vec3 vFg;uniform vec4 uW[3];\n#ifdef AT\nvarying float vRef;\n#endif\n"
    "void main(){vec4 q=vec4(aPos.xyz*uMt[0].xyz+uMt[1].xyz,1.0);vec3 w=vec3(dot(uW[0],q),dot(uW[1],q),dot(uW[2],q));\n"
    "vec2 r=vec2(w.y,-w.x)*inversesqrt(dot(w.xy,w.xy)+1.0);w.xy+=r*(aNrm.x*aCol.a*uMt[6].x);\n"
    "vec4 c=clipp(w);gl_Position=outp(c);vUv=aUv;vec4 fg=fogv(c);vL=vec4(uF[8].rgb*fg.a,1.0);vFg=fg.rgb;\n#ifdef AT\nvRef=uMt[4].x;\n#endif\n}\n";
static const char k_grass_vs[] =
    "varying vec2 vUv;varying vec4 vL;varying vec3 vFg;uniform vec4 uW[3];\n#ifdef AT\nvarying float vRef;\n#endif\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec4 q=vec4(p,1.0);vec3 w=vec3(dot(uW[0],q),dot(uW[1],q),dot(uW[2],q));\n"
    "float t=fract((p.x+p.y)/128.0+uF[6].w)*2.0-1.0;float y=4.0*t*(1.0-abs(t));\n"
    "w.xy+=uF[6].xy*(y*(0.775+0.225*abs(y))*uF[6].z*aCol.a*aCol.a);\n"
    "vec4 c=clipp(w);gl_Position=outp(c);vUv=aUv*uMt[5].xy+uMt[5].zw;vec4 fg=fogv(c);vec3 n=aNrm.xyz;\n"
    "vec3 li=ambv(n)+uF[17].rgb*(clamp(dot(n,uD[4].xyz),0.0,1.0)*uD[4].w);\n"
    "vL=vec4(li*aCol.rgb*fg.a,uMt[2].a*clamp(uMt[6].x-length(w)*uMt[6].y,0.0,1.0));vFg=fg.rgb;\n#ifdef AT\nvRef=uMt[4].x;\n#endif\n}\n";

static const char k_water_vs[] =
    "varying vec4 vT;varying vec3 vE;varying vec4 vFg;varying vec4 vW;varying vec2 vR;varying vec3 vS;uniform vec4 uW[3];uniform vec4 uOff;\n"
    "void main(){vec4 q=vec4(aPos.xyz*uMt[0].xyz+uMt[1].xyz,1.0);vec3 w=vec3(dot(uW[0],q),dot(uW[1],q),dot(uW[2],q));\n"
    "vec4 c=clipp(w);gl_Position=outp(c);vT=vec4(w.xy*uMt[5].x+uOff.xy,w.xy*uMt[5].y+uOff.zw);\n"
    "float ds=max(length(w),1e-3);vE=-w*0.00390625;vFg=fogv(c);float d=aCol.a;float sh=(1.0-d)*(1.0-d);float m=1.002-sh*sh*uMt[5].w;\n"
    "vW=vec4(mix(uMt[2].rgb,uMt[3].rgb,d)*uF[13].rgb*m,m);\n"
    "float nr=clamp((8192.0-ds)*uMt[5].z,0.0,1.0);float ry=nr*(1.0+(d-1.0)*uMt[3].a);vR=vec2((1.0-nr)+ry*uMt[2].a,ry*(1.0-uMt[2].a));\n"
    "float e=-w.z/ds;float h=clamp(1.1-3.8*e,0.0,1.0);float u=clamp(2.15*e-0.69,0.0,1.0);\n"
    "vec3 sk=mix(mix(uF[12].rgb,uF[11].rgb,h),uF[10].rgb,u);\n"
    "if(uF[7].w>0.0){float r=floor(uF[7].w/65536.0),g=floor(uF[7].w/256.0)-r*256.0;sk=vec3(r,g,uF[7].w-(r*256.0+g)*256.0)/255.0;}\n" /* indoors: the room's picture */
    "vS=mix(uMt[4].rgb*uF[13].rgb,sk,uMt[4].a*uF[13].w);}\n";
static const char k_water_fs[] =
    "varying vec4 vT;varying vec3 vE;varying vec4 vFg;varying vec4 vW;varying vec2 vR;varying vec3 vS;uniform sampler2D uT0;"
    "uniform vec4 uSun;uniform vec4 uDisc;uniform vec4 uX;\n"
    "void main(){vec3 t=texture2D(uT0,vT.xy).xyz+texture2D(uT0,vT.zw).xyz-1.0;vec3 n=normalize(t*uX.y+vec3(0.0,0.0,1.0));\n"
    "vec3 v=normalize(vE);float nv=dot(n,v);float x=1.0-clamp(nv,0.0,1.0);float x2=x*x;float k=vR.x+vR.y*(x2*x2*x);\n"
    "float a=vW.a+k-vW.a*k;float nl=dot(n,uSun.xyz);float r=clamp(2.0*nv*nl-dot(v,uSun.xyz),0.001,1.0);\n"
    "vec3 c=(vW.rgb*((0.75+0.35*clamp(nl,0.0,1.0))*(1.0-k))+vS*k+uDisc.rgb*(pow(r,uX.x)*uX.z))/a;\n"
    "gl_FragColor=vec4(grd(c*vFg.a+vFg.rgb),a);}\n";

static const char k_effect_vs[] =
    "varying vec2 vUv;varying vec4 vC;varying vec4 vFg;\n"
    "#ifdef LODSNOW\nuniform mediump vec4 uV;\n#endif\n"
    "#ifdef AT\nvarying float vRef;\n#endif\n"
    "#ifdef SKIN\n#ifndef NB\n#define NB 192\n#endif\nuniform vec4 uB[NB];\n#endif\n"
    "#ifdef FALLOFF\nuniform vec4 uEye;\n#endif\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec3 n=aNrm.xyz;\n"
    "#ifdef SKIN\n"
    "ivec4 b=ivec4(aBone)*3;\n"
    "vec4 r0=uB[b.x]*aWt.x+uB[b.y]*aWt.y+uB[b.z]*aWt.z+uB[b.w]*aWt.w;\n"
    "vec4 r1=uB[b.x+1]*aWt.x+uB[b.y+1]*aWt.y+uB[b.z+1]*aWt.z+uB[b.w+1]*aWt.w;\n"
    "vec4 r2=uB[b.x+2]*aWt.x+uB[b.y+2]*aWt.y+uB[b.z+2]*aWt.z+uB[b.w+2]*aWt.w;\n"
    "vec4 q=vec4(p,1.0);p=vec3(dot(r0,q),dot(r1,q),dot(r2,q));n=vec3(dot(r0.xyz,n),dot(r1.xyz,n),dot(r2.xyz,n));\n"
    "#endif\n"
    "vec4 c=clipp(p);gl_Position=outp(c);vUv=aUv*uMt[5].xy+uMt[5].zw;vec4 k=aCol*uMt[2];\n"
    "#ifdef FALLOFF\n"
    "vec3 v=uEye.xyz-p;float nv=abs(dot(n,v))*inversesqrt(dot(v,v)*dot(n,n)+1e-6);k.a*=mix(uMt[6].w,uMt[6].z,clamp(nv*uMt[6].x+uMt[6].y,0.0,1.0));\n"
    "#endif\n"
    "#ifndef PALC\nk.rgb*=mix(vec3(1.0),uF[7].rgb,uMt[4].z);\n#endif\n"
    "vC=k;\n#ifdef AT\nvRef=uMt[4].x;\n#endif\n"
    "#ifdef FAR\ngl_Position=c.xyww;vFg=vec4(0.0,0.0,0.0,uF[4].w);\n#else\nvFg=fogv(c);\n#endif\n"
    /* PF_VEIL: many layers of them cover the picture, so each pixel gets one texture and one step: the sheet is of one colour, and
     * its palette (opacity by the sheet's alpha and the vertex's) is close to a straight line in the first, by the second */
    "#ifdef LODSNOW\nvec3 g=k.rgb*vec3(0.818,0.839,0.842)*vFg.a+vFg.rgb;float s=clamp(k.a,0.0,1.0);\n"
    "vC=vec4(g+uV.rgb*dot(g,vec3(0.2125,0.7154,0.0721)),((4.425*s-12.571)*s+7.526)*s+1.754);vFg=vec4(((-3.145*s+7.553)*s-2.828)*s-1.685);\n#endif\n}\n";
static const char k_particle_vs[] = /* corners built on the CPU, camera-relative */
    "varying vec2 vUv;varying vec4 vC;varying vec4 vFg;\n#ifdef AT\nvarying float vRef;\n#endif\n"
    "void main(){\n#ifdef AT\nvRef=uMt[4].x;\n#endif\nvec4 c=clipp(aPos.xyz);gl_Position=outp(c);vUv=aUv;vec4 k=aCol*uMt[2];k.rgb*=mix(vec3(1.0),uF[7].rgb,uMt[4].z);vC=k;vFg=fogv(c);}\n";
/* a gradient is looked up at its finest level: from the texels beside it (its coordinate jumps with t) the GPU took a coarse
 * one, whose average showed as 2x2 blocks on every dust mote in a beam of light.
 * uX.zw = half a texel of it: a texture something else uses too may repeat, and its clear first texels then took in the opaque
 * last ones (flames as orange squares) */
static const char k_effect_fs[] =
    "varying vec2 vUv;varying vec4 vC;varying vec4 vFg;uniform sampler2D uT0;\n"
    "#if defined(PALC)||defined(PALA)\nuniform sampler2D uT1;uniform vec4 uX;\n#endif\n"
    "#ifdef AT\nvarying float vRef;\n#endif\n"
    "#ifdef LODSNOW\nvoid main(){gl_FragColor=vec4(vC.rgb,texture2D(uT0,vUv).a*vC.a+vFg.a);}\n#else\n"
    "void main(){vec4 t=texture2D(uT0,vUv);vec4 c=t*vC;\n"
    "#ifdef PALC\nc.rgb=texture2D(uT1,clamp(vec2(t.g,vC.r*uX.y),uX.zw,1.0-uX.zw),-12.0).rgb*uX.x;\n#endif\n"
    "#ifdef PALA\nc.a=texture2D(uT1,clamp(vec2(t.a,vC.a),uX.zw,1.0-uX.zw),-12.0).a;\n#endif\n"
    "#ifdef AT\nif(c.a<=vRef)discard;\n#endif\n"
    "#ifdef ADD\ngl_FragColor=vec4(grd(c.rgb*vFg.a),c.a);\n#else\n"
    "#ifdef PALC\nfloat o=max(1.0,max(c.r,max(c.g,c.b)));c.rgb/=o;c.a=clamp(c.a*o,0.0,1.0);\n#endif\n"
    "gl_FragColor=vec4(grd(c.rgb*vFg.a+vFg.rgb),c.a);\n#endif\n}\n#endif\n";

static const char k_lichen_vs[] = /* shaders/lichen_v.cg, _f.cg: uEd[0] the way it is thrown in object space, [1].x how solid */
    "varying vec4 vUv;varying float vB;uniform vec4 uEd[2];\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec4 c=clipp(p);gl_Position=outp(c);float w=clamp(dot(normalize(aNrm.xyz),uEd[0].xyz)+uEd[0].w,0.0,1.0);\n"
    "vUv=vec4(aUv*uMt[5].xy+uMt[5].zw,clamp(aCol.a*4.0,0.0,1.0)*uEd[1].x*fogv(c).a,w);vB=fract(sin(dot(aPos.xyz,vec3(12.9898,78.233,37.719)))*437.5);}\n";
static const char k_lichen_fs[] =
    "varying vec4 vUv;varying float vB;uniform sampler2D uT0;\n"
    "void main(){vec3 c=texture2D(uT0,vUv.xy).rgb;c=vB>0.5?vec3(0.0,0.02,1.0)*c.b:c;c*=vUv.z*clamp(vUv.w*8.0,0.0,1.0)*4.0;c/=max(1.0,max(c.g,c.b));gl_FragColor=vec4(grd(c),1.0);}\n";

static const char k_sky_vs[] = /* full grade per vertex, folded: y = alpha c + beta, then y + V dot(y) */
    "varying vec3 vC;void main(){vec4 c=clipp(aPos.xyz);gl_Position=c.xyww;vec3 k=uF[10].rgb*aCol.r+uF[11].rgb*aCol.g+uF[12].rgb*aCol.b+uF[10].w;\n"
    "vC=k*uF[4].w+uF[4].rgb;}\n";
static const char k_sky_fs[] = "varying vec3 vC;void main(){gl_FragColor=vec4(grd(vC),1.0);}\n";
static const char k_precip_vs[] = /* shaders/precip_v.cg: 1000 quads in a box that wraps round the camera */
    "varying vec3 vUv;varying float vG;\n"
    "void main(){vec4 e=uMt[6];vec4 r=uMt[4];vec4 s=uMt[5];vec2 c=aNrm.xy*r.x;vec2 o=(aCol.xy*2.0-1.0)*r.y;\n"
    "vec3 q=(fract(aPos.xyz*(1.0/32768.0)+e.xyz)-0.5)*e.w+uMt[1].xyz;vec4 p=clipp(q-uMt[7].xyz*(0.5-0.5*c.y));\n"
    "p.x+=c.x*s.x-c.y*s.y+o.x*s.x-o.y*s.y;p.y+=(c.x*s.y+c.y*s.x)*s.z+o.x*s.y+o.y*s.x;gl_Position=outp(p);vUv=vec3(aUv,r.z);vG=uF[4].w;}\n";
static const char k_precip_fs[] =
    "varying vec3 vUv;varying float vG;uniform sampler2D uT0;\n"
    "void main(){vec4 t=texture2D(uT0,vUv.xy);gl_FragColor=vec4(grd(t.rgb*vG),t.a*vUv.z);}\n";

/* An effect shader over a body (shaders/inc_membrane_*.cg); its edge is worked out at the vertices */
static const char k_membrane_vs[] =
    "varying vec4 vUv;varying vec4 vC;varying vec4 vE;varying vec4 vFg;uniform vec4 uEye;uniform vec4 uW[3];\n"
    "#ifdef SKIN\n#ifndef NB\n#define NB 192\n#endif\nuniform vec4 uB[NB];\n#endif\n"
    "void main(){vec3 p=aPos.xyz*uMt[0].xyz+uMt[1].xyz;vec3 n=aNrm.xyz;\n"
    "#ifdef SKIN\n"
    "ivec4 b=ivec4(aBone)*3;\n"
    "vec4 r0=uB[b.x]*aWt.x+uB[b.y]*aWt.y+uB[b.z]*aWt.z+uB[b.w]*aWt.w;\n"
    "vec4 r1=uB[b.x+1]*aWt.x+uB[b.y+1]*aWt.y+uB[b.z+1]*aWt.z+uB[b.w+1]*aWt.w;\n"
    "vec4 r2=uB[b.x+2]*aWt.x+uB[b.y+2]*aWt.y+uB[b.z+2]*aWt.z+uB[b.w+2]*aWt.w;\n"
    "vec4 q=vec4(p,1.0);p=vec3(dot(r0,q),dot(r1,q),dot(r2,q));n=vec3(dot(r0.xyz,n),dot(r1.xyz,n),dot(r2.xyz,n));\n"
    "#endif\n"
    "vec4 c=clipp(p);gl_Position=outp(c);vUv=vec4(aUv*uMt[5].xy+uMt[5].zw,aUv*uMt[6].xy+uMt[6].zw);vUv.y+=dot(uW[2],vec4(p,1.0))*uMt[7].x+uMt[7].y;\n"
    "vec3 v=uEye.xyz-p;float nv=dot(n,v)*inversesqrt(dot(v,v)*dot(n,n)+1e-6);float m=pow(clamp(1.0-nv,1e-3,1.0),uMt[4].x);float e=m*uMt[3].a;\n"
    "vec4 fg=fogv(c);vC=uMt[2];vE=vec4(uMt[3].rgb*(e*m),e);\n"
    "#ifdef ADD\nvFg=vec4(0.0,0.0,0.0,fg.a);\n#else\nvFg=fg;\n#endif\n}\n";
static const char k_membrane_fs[] =
    "varying vec4 vUv;varying vec4 vC;varying vec4 vE;varying vec4 vFg;uniform sampler2D uT0;uniform vec4 uX;\n"
    "#if defined(PALC)||defined(PALA)\nuniform sampler2D uT1;\n#endif\n"
    "#if defined(AT)||defined(HOLES)\nuniform sampler2D uT2;\n#endif\n"
    "void main(){\n"
    "#ifdef AT\nif(texture2D(uT2,vUv.zw).a<=uX.y)discard;\n#endif\n#ifdef HOLES\nif(texture2D(uT2,vUv.zw).a>uX.y)discard;\n#endif\n"
    "vec4 t=texture2D(uT0,vUv.xy);float f=t.a*vC.a;float a=f+vE.a;\n"
    "#ifdef PALA\na=texture2D(uT1,clamp(vec2(t.a,vC.a+vE.a),uX.zw,1.0-uX.zw),-12.0).a;f=vC.a;\n#endif\n"
    "#ifdef PALC\nvec3 c=texture2D(uT1,clamp(vec2(t.g,vC.r),uX.zw,1.0-uX.zw),-12.0).rgb*uX.x;\n#else\nvec3 c=(t.rgb+vC.rgb)*f+vE.rgb;\n#endif\n"
    "a=clamp(a,0.0,1.0);float o=max(1.0,max(c.r,max(c.g,c.b)));gl_FragColor=vec4(grd(c/o*vFg.a+vFg.rgb),a*o);}\n";

static const char k_blood_vs[] =
    "attribute vec4 aPos;attribute vec2 aUv;attribute vec4 aCol;varying vec4 vUv;varying float vA;uniform vec4 uOff;\n"
    "void main(){gl_Position=vec4(aPos.xy,0.0,1.0);vUv=vec4(aUv,aUv+(aPos.xy-uOff.xy)*vec2(0.05,-0.05));vA=aCol.a;}\n";
static const char k_blood_fs[] =
    "precision mediump float;varying vec4 vUv;varying float vA;uniform sampler2D uT0;uniform sampler2D uT1;\n"
    "void main(){vec4 t=texture2D(uT0,vUv.xy);float a=vA*t.a;gl_FragColor=vec4(mix(a*(t.rgb-1.0)+1.0,texture2D(uT1,vUv.zw).rgb,a),1.0);}\n";
static const char k_layer_vs[] =
    "varying vec2 vUv;varying float vA;uniform vec4 uW[3];void main(){vec4 q=vec4(aPos.xyz,1.0);vec3 w=vec3(dot(uW[0],q),dot(uW[1],q),dot(uW[2],q));\n"
    "vec4 c=clipp(w);gl_Position=c.xyww;vUv=aUv*uMt[5].xy+uMt[5].zw;vA=aCol.a;}\n";
static const char k_layer_fs[] =
    "varying vec2 vUv;varying float vA;uniform sampler2D uT0;uniform vec4 uX;uniform vec4 uRef;\n"
    "void main(){vec4 t=texture2D(uT0,vUv);gl_FragColor=vec4(t.rgb*uX.rgb+uRef.rgb,t.a*uX.a*vA);}\n";

static const char k_ui_vs[] =
    "attribute vec4 aPos;attribute vec2 aUv;attribute vec4 aCol;attribute vec4 aNrm;varying vec2 vUv;varying vec4 vC;varying vec3 vA;\n"
    "void main(){gl_Position=vec4(aPos.x/480.0-1.0,1.0-aPos.y/272.0,0.0,1.0);vUv=aUv;vC=aCol;vA=aNrm.rgb;}\n";
static const char k_ui_fs[] =
    "precision mediump float;varying vec2 vUv;varying vec4 vC;varying vec3 vA;uniform sampler2D uT0;\n"
    "void main(){vec4 t=texture2D(uT0,vUv)*vC;gl_FragColor=vec4(t.rgb+vA,t.a);}\n";

static const char k_shadow_vs[] = "void main(){gl_Position=uD[0].w>1e8?vec4(aPos.xyz,1.0):outp(clipp(aPos.xyz));}\n";
static const char k_shadow_fs[] = "uniform vec4 uX;void main(){gl_FragColor=uX;}\n";

static const char k_mapcloud_vs[] =
    "varying vec4 vT0;varying vec4 vT1;varying vec3 vSl;varying vec3 vOf;varying vec4 vOv;varying vec3 vM;varying vec3 vAd;uniform vec4 uW[3];\n"
    "void main(){vec4 q4=vec4(aPos.xyz*uMt[0].xyz+uMt[1].xyz,1.0);vec3 w=vec3(dot(uW[0],q4),dot(uW[1],q4),dot(uW[2],q4));vec4 c=clipp(w);gl_Position=outp(c);\n"
    "vec3 p=w+uF[9].xyz;vec2 q=p.xy*1e-5;float dr=uF[5].x/200.0;\n"
    "vT0=vec4(dot(q,vec2(-0.501884,-0.144011))+1.49944+dr,dot(q,vec2(-0.172813,0.418237))-0.184302,"
    "dot(q,vec2(-1.030158,0.287238))+1.648517+dr,dot(q,vec2(0.344685,0.858466))-0.053001);\n"
    "vT1=vec4(q.x*-2.184043+1.722424+dr,q.y*1.820037+0.307082,p.xy/524288.0+0.5);\n"
    "vec3 v=aCol.rgb;vSl=(3.3-2.05*clamp(v*2.5-1.5,0.0,1.0))*clamp(v*10.0,0.0,1.0);vOf=(v*(v*0.1+0.66)-0.86)*vSl;\n"
    "vOv=vec4((p.z+16000.0+vec3(-1000.0,0.0,500.0))*0.00018,10.44);vec3 li=ambv(aNrm.xyz)+SUN*abs(dot(aNrm.xyz,uD[4].xyz));vec4 fg=fogv(c);\n"
    "vM=uMt[2].rgb*mix(vec3(1.0),li,uMt[4].z)*fg.a;vAd=fg.rgb;}\n";
static const char k_mapcloud_fs[] =
    "varying vec4 vT0;varying vec4 vT1;varying vec3 vSl;varying vec3 vOf;varying vec4 vOv;varying vec3 vM;varying vec3 vAd;uniform sampler2D uT0;uniform sampler2D uT1;\n"
    "void main(){vec4 l=texture2D(uT0,vT0.xy);vec4 m=texture2D(uT0,vT0.zw);vec4 t=texture2D(uT0,vT1.xy);float d=texture2D(uT1,vT1.zw).r;\n"
    "vec3 a=clamp(vec3(l.a,m.a,t.a)*vSl+vOf,0.0,1.0)*clamp(vOv.rgb-d*vOv.a,0.0,1.0);vec3 c=mix(mix(l.rgb,m.rgb,a.y),t.rgb,a.z);vec3 e=1.0-a;\n"
    "gl_FragColor=vec4(grd(c*vM+vAd),1.0-e.x*e.y*e.z);}\n";

static const struct { const char *vs, *fs; } k_src[K_COUNT] = {
    [K_LIT] = {k_lit_vs, k_lit_fs}, [K_TERRAIN] = {k_terrain_vs, k_terrain_fs}, [K_LODLAND] = {k_land_vs, k_land_fs},
    [K_TREELOD] = {k_treelod_vs, k_lit_fs}, [K_GRASS] = {k_grass_vs, k_lit_fs}, [K_WATER] = {k_water_vs, k_water_fs},
    [K_EFFECT] = {k_effect_vs, k_effect_fs}, [K_PARTICLE] = {k_particle_vs, k_effect_fs}, [K_SKY] = {k_sky_vs, k_sky_fs},
    [K_PRECIP] = {k_precip_vs, k_precip_fs}, [K_SKYLAYER] = {k_layer_vs, k_layer_fs}, [K_UI] = {k_ui_vs, k_ui_fs},
    [K_MAPCLOUD] = {k_mapcloud_vs, k_mapcloud_fs}, [K_SHADOW] = {k_shadow_vs, k_shadow_fs},
    [K_MEMBRANE] = {k_membrane_vs, k_membrane_fs}, [K_BLOOD] = {k_blood_vs, k_blood_fs}};

static GlProg s_prog[400];
static u32 s_nprog;

static GLuint compile(GLenum type, const char *def, const char *head, const char *cut, const char *body, u32 key) {
    const char *src[4] = {def, head, cut, body};
    GLuint s = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(s, 4, src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[600] = "";
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        OSK_LOGE("gles: %s shader 0x%x: %s", type == GL_VERTEX_SHADER ? "vertex" : "fragment", (unsigned)key, log);
    }
    return s;
}

/* A program takes the driver 20 to 60 ms, a stutter each time something new comes into view: those a game needs are built
 * at the start. What is missing here is noted in programs1.txt and is there from the next start on (new name when the PF_ bits change). */
static const u32 k_warm[] = {
    0xc0007, 0xc000110, 0xc000010, 0xb, 0xa, 0x8, 0x7, 0x5, 0x4c0006, 0x44000110, 0x44000010, 0x44000000,
    0x4000420, 0x4000030, 0x4000020, 0x4000010, 0x2800001, 0x24000420, 0x2000, 0x1800001, 0x14001820, 0x14000420, 0x14000230, 0x14000020,
    0x1000001, 0xc000000, 0x4000110, 0x4000050, 0x4000040, 0x4000000, 0x13, 0x10002, 0x14000030, 0x24000030, 0x24000020, 0x2000001,
    0xc0006, 0x6, 0x100006, 0x10000, 0x0, 0xc018000, 0x44010000, 0x400006, 0x18000, 0x4018000, 0x40006, 0x14,
    0x440006, 0xc000050, 0x4000150, 0x2040, 0xc010000, 0xc000040, 0x40, 0x10, 0xc000150, 0x4000460, 0x4000100, 0x14000220,
    0xc418000, 0x44000100, 0x418000, 0x4000200, 0x2800041, 0x24000060, 0x2000041, 0x14000060, 0x4418000, 0xc004010, 0xc004000, 0x800001,
    0x4010000, 0x4004000, 0xc000020, 0x40007, 0x2c000030, 0x2c000020, 0x14001860, 0x14000460, 0xc000030, 0xc, 0x80006, 0x44418000,
    0x4004010, 0x2c000420, 0x110, 0x100007, 0x5c0006, 0x580006, 0x4004110, 0x4001800, 0x4000060, 0x24000460, 0x24000070, 0x1c0007,
    0x14000070, 0xf, 0xc004110, 0xc000420, 0xc000090, 0xc000080, 0x9, 0x540006, 0x500006, 0x50, 0x480006, 0x4010,
    0x4000240, 0x4000070, 0x4000, 0x2c000060, 0x201c002e, 0x1c002e, 0x1c000e, 0x1c000420, 0x1800041, 0x140006, 0x14000270, 0x14000260,
    0x101c003e, 0x101c002e, 0x100017, 0xc004040, 0xc000460, 0x90, 0x80007, 0x80, 0x500016, 0x4040, 0x4004040, 0x4001840,
    0x40002000, 0x2c000460, 0x2c000070, 0x2800081, 0x2080, 0x204c0026, 0x201c003e, 0x2010003e, 0x2010002e, 0x1c001820, 0x1c0006, 0x1c000460,
    0x1c000230, 0x1c000220, 0x1c000030, 0x1c000020, 0x180007, 0x16, 0x150, 0x140007, 0x1010003e, 0x1010002e, 0x100c0026, 0x10002e,
    0x10000e, 0x44018000};
static int s_warm; /* 1: past the start, new ones are noted */
#define WARM_FILE "ux0:data/opensk/programs1.txt"
static void warm(void *a) {
    (void)a;
    const u64 t0 = now_us();
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k_warm); i++) gl_prog(k_warm[i]);
    FILE *f = fopen(WARM_FILE, "r");
    unsigned v;
    if (f) {
        while (s_nprog < 300u && fscanf(f, "%x", &v) == 1) if ((v & 15u) < OSK_ARRAY_COUNT(k_src) && k_src[v & 15u].vs) gl_prog(v);
        fclose(f);
    }
    s_warm = 1;
    OSK_LOGI("gles: %u programs ready in %u ms", (unsigned)s_nprog, (unsigned)((now_us() - t0) / 1000u));
}
void osk_gfx_sunverts_prewarm(void) { gl_call(warm, NULL); } /* the Vita's hook for the same thing */
static void warm_note(u32 key) {
    FILE *f = fopen(WARM_FILE, "a");
    if (f) fprintf(f, "%x\n", (unsigned)key), fclose(f);
}

GlProg *gl_prog(u32 key) {
    static u32 idx[512]; /* open addressing: program number + 1 */
    u32 h = key * 0x9E3779B1u >> 23;
    while (idx[h]) {
        if (s_prog[idx[h] - 1].key == key) return &s_prog[idx[h] - 1];
        h = (h + 1) & 511;
    }
    if (s_nprog == 400) return &s_prog[0];
    GlProg *p = &s_prog[s_nprog];
    idx[h] = ++s_nprog;
    const u64 t0 = now_us();
    p->key = key;
    static const struct { u32 f; const char *n; } k_def[] = {
        {PF_AT, "AT"}, {PF_SKIN, "SKIN"}, {PF_PL2, "PLN 2"}, {PF_PL4, "PLN 4"}, {PF_TREE, "TREE"}, {PF_HAIR, "HAIR"}, {PF_TINT, "TINT"},
        {PF_FACE, "FACE"}, {PF_DETAIL, "DETAIL"}, {PF_GLOW, "GLOW"}, {PF_SNOW, "SNOW"}, {PF_LODSNOW, "LODSNOW"}, {PF_NOVA, "NOVA"},
        {PF_CUT, "CUT"}, {PF_PALC, "PALC"}, {PF_PALA, "PALA"}, {PF_ADD, "ADD"}, {PF_FAR, "FAR"}, {PF_FALLOFF, "FALLOFF"}, {PF_FOLD, "FOLD"}, {PF_LINFOG, "LINFOG"}, {PF_BONE8, "NB 24"}, {PF_BONE24, "NB 72"}, {PF_BATCH, "BATCH"}, {PF_HOLES, "HOLES"}};
    char def[640];
    int n = 0;
    def[0] = 0;
    for (u32 i = 0; i < OSK_ARRAY_COUNT(k_def); i++)
        if (key & k_def[i].f) n += snprintf(def + n, sizeof def - (size_t)n, "#define %s\n", k_def[i].n);
    snprintf(def + n, sizeof def - (size_t)n, "#define LAYERS %u\n", (unsigned)(key >> 23 & 7));
    const u32 k = key & 15;
    const int ui = k == K_UI || k == K_BLOOD, lichen = k == K_EFFECT && (key & PF_LICHEN);
    static char text[sizeof k_lit_vs + 2048], ftext[sizeof k_lit_fs + 2048];
    const char *vs = lichen ? k_lichen_vs : k_src[k].vs, *fs = lichen ? k_lichen_fs : k_src[k].fs;
    if (k == K_TERRAIN && (key & PF_SHADE)) {
        vs = edited(text, sizeof text, vs, k_shade_vs, OSK_ARRAY_COUNT(k_shade_vs));
        fs = edited(ftext, sizeof ftext, fs, k_shade_fs, OSK_ARRAY_COUNT(k_shade_fs));
    } else if (k == K_LIT && (key & PF_SHADE)) {
        vs = edited(text, sizeof text, vs, k_shade_lit_vs, OSK_ARRAY_COUNT(k_shade_lit_vs));
        fs = edited(ftext, sizeof ftext, fs, k_shade_lit_fs, OSK_ARRAY_COUNT(k_shade_lit_fs));
    } else if (k == K_LIT && (key & (PF_LODSNOW | PF_SNOWPX | PF_AT)) == (PF_LODSNOW | PF_SNOWPX | PF_AT))
        fs = edited(ftext, sizeof ftext, fs, k_snow_cut_fs, OSK_ARRAY_COUNT(k_snow_cut_fs));
    else if (k == K_WATER && (key & PF_FLOW)) vs = edited(text, sizeof text, vs, k_flow_vs, OSK_ARRAY_COUNT(k_flow_vs));
    const GLuint v = compile(GL_VERTEX_SHADER, def, ui ? "" : k_vs_head, "", vs, key);
    const GLuint f = compile(GL_FRAGMENT_SHADER, def, ui ? "" : k_fs_head, ui ? "" : k_cut_fs, fs, key);
    p->id = glCreateProgram();
    glAttachShader(p->id, v);
    glAttachShader(p->id, f);
    static const char *k_at[6] = {"aPos", "aNrm", "aUv", "aCol", "aWt", "aBone"};
    for (u32 i = 0; i < 6; i++) glBindAttribLocation(p->id, i, k_at[i]);
    glLinkProgram(p->id);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p->id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[600] = "";
        glGetProgramInfoLog(p->id, sizeof log, NULL, log);
        OSK_LOGE("gles: link 0x%x: %s", (unsigned)key, log);
    }
    for (u32 i = 0; i < 6; i++)
        if (glGetAttribLocation(p->id, k_at[i]) >= 0) p->attribs |= (u8)(1u << i);
    glUseProgram(p->id);
    g_gl.prog = p;
    for (int i = 0; i < 6; i++) {
        char s[4] = {'u', 'T', (char)('0' + i), 0};
        const GLint l = glGetUniformLocation(p->id, s);
        if (l >= 0) glUniform1i(l, i);
    }
#define U(m, name) p->m = glGetUniformLocation(p->id, name)
    U(uD, "uD"); U(uMt, "uMt"); U(uF, "uF"); U(uL, "uL"); U(uB, "uB"); U(uW, "uW"); U(uEye, "uEye"); U(uV, "uV"); U(uTint, "uTint");
    U(uCut, "uCut"); U(uSn, "uSn"); U(uUp, "uUp"); U(uRows, "uRows"); U(uRef, "uRef"); U(uSun, "uSun"); U(uDisc, "uDisc"); U(uX, "uX");
    U(uOff, "uOff"); U(uEd, "uEd"); U(uQ, "uQ"); U(uQp, "uQp");
#undef U
    p->frame = g_gl.block_gen - 1;
    g_gl.ex.programs_created++;
    g_gl.ex.program_us += (u32)(now_us() - t0);
    OSK_LOGI("gles: program 0x%x (%u) %u us", (unsigned)key, (unsigned)k, (unsigned)(now_us() - t0));
    if (s_warm) warm_note(key);
    return p;
}

/* Fragment constants are part of the microcode on this GPU: every change waits for the draws that use the old ones. So they
 * change only when they must (what differs per draw travels through a varying instead). */
void gl_frag4(GlProg *p, int slot, GLint loc, const f32 v[4]) {
    if (loc < 0 || (p->fv_set[slot] && !memcmp(p->fv[slot], v, 16))) return;
    memcpy(p->fv[slot], v, 16);
    p->fv_set[slot] = 1;
    glUniform4fv(loc, 1, v);
}

/* ---- state cache ---- */
void gl_use(GlProg *p) {
    if (g_gl.prog != p) {
        glUseProgram(p->id);
        g_gl.prog = p;
        g_gl.st.program_changes++;
    }
    if (p->frame != g_gl.block_gen) {
        p->frame = g_gl.block_gen;
        if (p->uF >= 0) glUniform4fv(p->uF, F_ROWS, g_gl.fb.v[0]);
        gl_frag4(p, 0, p->uV, g_gl.V);
        gl_frag4(p, 1, p->uDisc, g_gl.fb.v[F_DISC]);
    }
}
void gl_state_forget(void) {
    g_gl.prog = NULL;
    memset(g_gl.tex, 0, sizeof g_gl.tex);
    g_gl.unit = -1;
    g_gl.vbo = g_gl.ibo = ~0u;
    g_gl.blend = -2, g_gl.depth_write = g_gl.cull = g_gl.offset = g_gl.depth_test = -1;
    g_gl.attribs = 0;
    for (u32 i = 0; i < 6; i++) glDisableVertexAttribArray(i);
}
void gl_bind_tex(int unit, OskGpuTexture h, OskGpuTexture fallback, u8 clamp) {
    GlTex *t = gl_tex_get(h);
    if (!t) t = gl_tex_get(fallback);
    if (!t) return;
    /* A texture's wrap mode is set once and can only go from clamp to repeat: changing it makes the driver wait until the GPU
     * has finished every draw that uses the texture (40 ms a frame for a leaf texture shared by trees and bushes). */
    if (t->wrap_set) clamp &= t->wrap;
    const int set = !t->npot && t->wrap != clamp;
    t->wrap_set = 1;
    if (g_gl.tex[unit] == t->id && !set) return;
    if (g_gl.unit != unit) glActiveTexture(GL_TEXTURE0 + (GLenum)unit), g_gl.unit = unit;
    if (g_gl.tex[unit] != t->id) {
        glBindTexture(GL_TEXTURE_2D, t->id);
        g_gl.tex[unit] = t->id;
        g_gl.st.texture_changes++;
    }
    if (set) {
        if ((t->wrap ^ clamp) & OSK_CLAMP_S) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clamp & OSK_CLAMP_S ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        if ((t->wrap ^ clamp) & OSK_CLAMP_T) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clamp & OSK_CLAMP_T ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        t->wrap = clamp;
    }
}
void gl_blend(int m) {
    static const GLenum k[13] = {GL_ONE, GL_ZERO, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA,
                                 GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_SRC_ALPHA_SATURATE, GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA};
    if (m == g_gl.blend) return;
    if (m < 0) glDisable(GL_BLEND);
    else {
        if (g_gl.blend < 0) glEnable(GL_BLEND);
        glBlendFunc(k[m >> 4], (m & 15) == 10 ? GL_ONE : k[m & 15]);
    }
    g_gl.blend = m;
}
void gl_depth(int test, int write) {
    if (test != g_gl.depth_test) {
        if (test) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        g_gl.depth_test = test;
    }
    if (write != g_gl.depth_write) glDepthMask((GLboolean)write), g_gl.depth_write = write;
}
void gl_cull(int on) {
    if (on == g_gl.cull) return;
    if (on) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    g_gl.cull = on;
}
void gl_poly_offset(int on) {
    if (on == g_gl.offset) return;
    if (on) glEnable(GL_POLYGON_OFFSET_FILL);
    else glDisable(GL_POLYGON_OFFSET_FILL);
    g_gl.offset = on;
}
void gl_vbo(GLuint b) { if (g_gl.vbo != b) glBindBuffer(GL_ARRAY_BUFFER, b), g_gl.vbo = b; }
void gl_ibo(GLuint b) { if (g_gl.ibo != b) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b), g_gl.ibo = b; }
void gl_attribs(u32 mask) {
    u32 d = mask ^ g_gl.attribs;
    for (u32 i = 0; d; i++, d >>= 1)
        if (d & 1) {
            if (mask >> i & 1) glEnableVertexAttribArray(i);
            else glDisableVertexAttribArray(i);
        }
    g_gl.attribs = mask;
}
void gl_count_draw(u32 tris) { g_gl.st.draw_calls++, g_gl.st.triangles += tris; }

/* ---- context ---- */
static int cfg_attr(EGLConfig c, EGLint a) {
    EGLint v = 0;
    eglGetConfigAttrib(s_dpy, c, a, &v);
    return v;
}
static int egl_choose(void) {
    static const EGLint want[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 5,
                                  EGL_GREEN_SIZE, 6, EGL_BLUE_SIZE, 5, EGL_DEPTH_SIZE, 16, EGL_NONE};
    EGLConfig c[64];
    EGLint n = 0;
    if (!eglChooseConfig(s_dpy, want, c, 64, &n) || n < 1) return -1;
    const char *x = eglQueryString(s_dpy, EGL_EXTENSIONS);
    const int nonlinear = x && strstr(x, "EGL_NV_depth_nonlinear") != NULL;
    int best = -1;
    for (int i = 0; i < n; i++) {
        const int d = cfg_attr(c[i], EGL_DEPTH_SIZE), nl = nonlinear && cfg_attr(c[i], 0x30E2) == 0x30E3;
        int s = d >= 24 ? 400 : nl ? 300 : 0;
        if (cfg_attr(c[i], EGL_RED_SIZE) == 8) s += 100;
        if (cfg_attr(c[i], EGL_STENCIL_SIZE) >= 8) s += 60; /* the shadows of bodies */
        s -= cfg_attr(c[i], EGL_SAMPLES) * 50 + cfg_attr(c[i], EGL_STENCIL_SIZE) + cfg_attr(c[i], EGL_ALPHA_SIZE) * 2;
        OSK_LOGI("egl config %d: rgb %d a %d depth %d nl 0x%x stencil %d samples %d", i, cfg_attr(c[i], EGL_RED_SIZE), cfg_attr(c[i], EGL_ALPHA_SIZE), d, cfg_attr(c[i], 0x30E2), cfg_attr(c[i], EGL_STENCIL_SIZE), cfg_attr(c[i], EGL_SAMPLES));
        if (cfg_attr(c[i], 0x30E1)) s -= 200; /* coverage samples */
        if (s > best) best = s, s_cfg = c[i];
    }
    OSK_LOGI("egl: %d configs, chosen rgba %d%d%d%d depth %d stencil %d nonlinear 0x%x", n, cfg_attr(s_cfg, EGL_RED_SIZE),
             cfg_attr(s_cfg, EGL_GREEN_SIZE), cfg_attr(s_cfg, EGL_BLUE_SIZE), cfg_attr(s_cfg, EGL_ALPHA_SIZE), cfg_attr(s_cfg, EGL_DEPTH_SIZE),
             cfg_attr(s_cfg, EGL_STENCIL_SIZE), nonlinear ? cfg_attr(s_cfg, 0x30E2) : 0);
    return 0;
}

static int surface_open(void) { /* waits until the activity shows a surface */
    s_win = osk_android_window(&s_win_gen);
    ANativeWindow_setBuffersGeometry(s_win, UI_W, UI_H, cfg_attr(s_cfg, EGL_NATIVE_VISUAL_ID)); /* the display hardware scales it up */
    s_surf = eglCreateWindowSurface(s_dpy, s_cfg, s_win, NULL);
    if (s_surf == EGL_NO_SURFACE || !eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) {
        OSK_LOGE("egl: surface failed 0x%x", eglGetError());
        return -1;
    }
    EGLint w = UI_W, h = UI_H;
    eglQuerySurface(s_dpy, s_surf, EGL_WIDTH, &w);
    eglQuerySurface(s_dpy, s_surf, EGL_HEIGHT, &h);
    g_gl.w = w, g_gl.h = h;
    eglSwapInterval(s_dpy, 1);
    glViewport(0, 0, w, h);
    OSK_LOGI("egl: surface %dx%d", w, h);
    return 0;
}
static void surface_close(void) {
    eglMakeCurrent(s_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (s_surf != EGL_NO_SURFACE) eglDestroySurface(s_dpy, s_surf);
    s_surf = EGL_NO_SURFACE;
    if (s_win) ANativeWindow_release(s_win);
    s_win = NULL;
}

void gl_context_release(void) { eglMakeCurrent(s_dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); }
void gl_context_take(void) {
    if (!eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) OSK_LOGE("egl: make current failed 0x%x", eglGetError());
}

OskResult osk_gfx_init(const OskGfxConfig *cfg) {
    g_gl.cfg = *cfg;
    s_dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    static const EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    if (!eglInitialize(s_dpy, NULL, NULL) || egl_choose() < 0) { OSK_LOGE("egl: no config"); return OSK_ERR_GENERIC; }
    s_ctx = eglCreateContext(s_dpy, s_cfg, EGL_NO_CONTEXT, ca);
    if (s_ctx == EGL_NO_CONTEXT || surface_open() < 0) { OSK_LOGE("egl: no context"); return OSK_ERR_GENERIC; }
    const char *x = (const char *)glGetString(GL_EXTENSIONS);
    OSK_LOGI("gles: %s / %s", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    for (const char *s = x; s && *s;) { /* log lines are short */
        char b[200];
        snprintf(b, sizeof b, "%s", s);
        const size_t n = strlen(b);
        OSK_LOGI("gles ext: %s", b);
        s += n;
    }
    g_gl.has_s3tc = x && (strstr(x, "texture_compression_s3tc") || strstr(x, "texture_compression_dxt"));
    g_gl.has_hf = x && strstr(x, "vertex_half_float");
    GLint nu = 0, nt = 0;
    glGetIntegerv(GL_MAX_VERTEX_UNIFORM_VECTORS, &nu);
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &nt);
    OSK_LOGI("gles: s3tc %d half float %d vertex uniforms %d texture units %d", g_gl.has_s3tc, g_gl.has_hf, nu, nt);
    if (!g_gl.has_s3tc || !g_gl.has_hf) OSK_LOGE("gles: a needed extension is missing");
    gl_state_forget();
    glDepthFunc(GL_LEQUAL);
    glPolygonOffset(-1.f, -2.f);
    glFrontFace(cfg->flags & OSK_GFX_F_FRONT_CW ? GL_CW : GL_CCW);
    g_gl.block_gen = 1;
    if (gl_res_init() < 0 || gl_ui_init() < 0 || gl_sky_init() < 0) return OSK_ERR_GENERIC;
    for (int i = 0; i < 3; i++) g_gl.clear[i] = (cfg->clear_rgba >> (8 * i) & 255) / 255.f;
    g_gl.ex.flip_late_us = -1;
    g_gl.ex.scene_ms = -1.f;
    g_gl.st.gpu_frame_ms = g_gl.last.gpu_frame_ms = -1.f;
    g_gl.ready = 1;
    return OSK_OK;
}
void osk_gfx_shutdown(void) {}

static u64 s_t_begin;
static u32 s_us_submit;
static void begin_frame(void *a) {
    (void)a;
    const u32 live = g_gl.ex.skipped_submeshes, pc = g_gl.ex.programs_created, pu = g_gl.ex.program_us, wb = g_gl.ex.wait_end_us;
    memset(&g_gl.ex, 0, sizeof g_gl.ex);
    g_gl.ex.skipped_submeshes = live, g_gl.ex.programs_created = pc, g_gl.ex.program_us = pu, g_gl.ex.wait_end_us = wb;
    g_gl.ex.flip_late_us = -1, g_gl.ex.scene_ms = -1.f;
    memset(&g_gl.st, 0, sizeof g_gl.st);
    g_gl.st.gpu_frame_ms = -1.f;
    s_t_begin = now_us();
    gl_save_picture(1);
    gl_depth(1, 1);
    glClearColor(g_gl.clear[0], g_gl.clear[1], g_gl.clear[2], 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    if (!gl_rt_recorded()) gl_ui_begin();
    g_gl.in_frame = 1;
}
void osk_gfx_begin_frame(void) { gl_call(begin_frame, NULL); }

static f32 s_fade, s_over[4];
void osk_gfx_fade(f32 a) { s_fade = a; }
void osk_gfx_overlay(const f32 c[4]) { if (c) memcpy(s_over, c, sizeof s_over); else s_over[3] = 0.f; }
static void black(void *a) {
    static const f32 k[4] = {0, 0, 0, 1};
    (void)a;
    gl_fill(k);
}
void osk_gfx_black(void) {
    if (g_gl.in_frame) gl_call(black, NULL);
}

static void end_frame(void *a) {
    (void)a;
    gl_save_picture(0);
    gl_fx_blood();
    if (s_over[3] > .002f) gl_fill(s_over);
    if (s_fade > .002f) {
        const f32 k[4] = {0, 0, 0, s_fade > 1.f ? 1.f : s_fade};
        gl_fill(k);
    }
    s_over[3] = s_fade = 0.f;
    gl_ui_flush();
    g_gl.in_frame = 0;
    const u64 t0 = now_us();
    const int ok = eglSwapBuffers(s_dpy, s_surf);
    const u64 t1 = now_us();
    g_gl.ex.wait_end_us = (u32)(t1 - t0);
    g_gl.st.gpu_mem_used_kb = (g_gl.tex_bytes + g_gl.mesh_bytes) >> 10;
    g_gl.st.gpu_mem_total_kb = 256u << 10;
    g_gl.st.cpu_submit_ms = (f32)s_us_submit * .001f;
    g_gl.last = g_gl.st;
    g_gl.frame++;
    { /* one line every 5 s: the only profiler there is on the device */
        static u64 t_log, us_swap, us_submit, us_wait;
        static u32 n, tris, draws, worst;
        static u64 t_prev;
        u32 rt_busy, rt_wait;
        osk_gfx_rt_times(&rt_busy, &rt_wait);
        if (t_prev && (u32)(t1 - t_prev) > worst) worst = (u32)(t1 - t_prev);
        t_prev = t1;
        n++, us_swap += t1 - t0, us_submit += s_us_submit, us_wait += rt_wait, tris += g_gl.st.triangles, draws += g_gl.st.draw_calls;
        if (!t_log) t_log = t1;
        else if (t1 - t_log > 5000000u) {
            const f32 s = (t1 - t_log) * 1e-6f;
            OSK_LOGI("perf fps=%.1f worst=%.1fms submit=%.1fms swap=%.1fms wait=%.1fms draws=%u tris=%u prog=%u tex=%u mem=%uMB+%uMB", n / s, worst * .001f,
                     us_submit * .001f / n, us_swap * .001f / n, us_wait * .001f / n, draws / n, tris / n, g_gl.st.program_changes, g_gl.st.texture_changes,
                     g_gl.tex_bytes >> 20, g_gl.mesh_bytes >> 20);
#ifdef OSK_PROF
            { extern u32 g_prof[12]; OSK_LOGI("prof loop=%.1f cull=%.1f prog=%.1f unif=%.1f tex=%.1f ptr=%.1f draw=%.1f bix=%.1f bdraw=%.1f outside=%.1f", g_prof[0] / 1e3 / n, g_prof[1] / 1e3 / n, g_prof[2] / 1e3 / n, g_prof[3] / 1e3 / n, g_prof[4] / 1e3 / n, g_prof[5] / 1e3 / n, g_prof[6] / 1e3 / n, g_prof[7] / 1e3 / n, g_prof[8] / 1e3 / n, g_prof[9] / 1e3 / n); memset(g_prof, 0, sizeof g_prof); }
#endif
            { u32 b, p, k; gl_batch_info(&b, &p, &k); OSK_LOGI("batches %u parts %u %u KB, drawn %u", b, p, k, g_gl.ex.merged_draws_saved); }
            t_log = t1, us_swap = us_submit = us_wait = 0, n = tris = draws = worst = 0;
        }
    }
    s_us_submit = 0;
    if (!ok || !osk_android_window_ok(s_win_gen)) { /* paused or the surface went away: wait here for the next one */
        if (!ok) OSK_LOGI("egl: swap failed 0x%x", eglGetError());
        surface_close();
        while (surface_open() < 0) {
            surface_close();
            struct timespec w = {0, 100000000};
            nanosleep(&w, NULL);
        }
        gl_state_forget();
    }
}
void osk_gfx_end_frame(void) {
    if (g_gl.in_frame) gl_call(end_frame, NULL);
}
void gl_submit_time(u32 us) { s_us_submit += us; }

const OskRenderStats *osk_gfx_stats(void) { return &g_gl.last; }
const OskGfxExtraStats *osk_gfx_extra_stats(void) { return &g_gl.ex; }
u32 osk_gfx_frame_index(void) { return g_gl.frame; }
void osk_gfx_set_debug(u32 f) { g_gl.dbg = f; }
u32 osk_gfx_debug(void) { return g_gl.dbg; }
void osk_gfx_set_actor_lod(f32 px) { g_gl.actor_lod_px = px; }

int gfx_bench_screenshot(const char *path);
typedef struct Shot { const char *path; int r; } Shot;
static int shot_write(const char *path) { /* 24-bit BMP of the back buffer */
    const u32 w = (u32)g_gl.w, h = (u32)g_gl.h, stride = (w * 3 + 3) & ~3u;
    u8 *p = (u8 *)malloc(w * h * 4), *o = (u8 *)calloc(1, stride);
    FILE *f = p && o ? fopen(path, "wb") : NULL;
    if (f) {
        glReadPixels(0, 0, (GLsizei)w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, p);
        u8 hd[54] = {'B', 'M'};
        const u32 v[13] = {54 + stride * h, 0, 54, 40, w, h, 1 | 24u << 16, 0, stride * h, 2835, 2835, 0, 0};
        memcpy(hd + 2, v, 52);
        fwrite(hd, 1, 54, f);
        for (u32 y = 0; y < h; y++) {
            for (u32 x = 0; x < w; x++)
                for (int c = 0; c < 3; c++) o[x * 3 + (u32)c] = p[(y * w + x) * 4 + 2 - (u32)c];
            fwrite(o, 1, stride, f);
        }
        fclose(f);
    }
    free(p);
    free(o);
    return f ? 0 : -1;
}
static void shot_run(void *a) {
    Shot *s = (Shot *)a;
    s->r = shot_write(s->path);
}
int gfx_bench_screenshot(const char *path) {
    Shot s = {path, -1};
    gl_call(shot_run, &s);
    return s.r;
}
