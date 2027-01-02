/* Edge-directed FXAA on the resolved back buffer. No MSAA on the game's single-sample FBOs. */
static GLuint or2_program(int twin){
 const char *src[2]={
 "#version 120\nvarying vec2 uv;uniform int flipY;void main(){gl_Position=gl_Vertex;uv=gl_Vertex.xy*.5+.5;if(flipY!=0)gl_Position.y=-gl_Position.y;}",
 "#version 120\nuniform int smoothEdges;uniform sampler2D img;uniform vec2 px;varying vec2 uv;"
 "float lum(sampler2D img,vec2 v){return dot(texture2D(img,v).rgb,vec3(.299,.587,.114));}"
 "vec4 resolveAA(sampler2D img,vec2 uv){vec4 c=texture2D(img,uv);if(smoothEdges==0){return c;}float m=dot(c.rgb,vec3(.299,.587,.114));"
 "float a=lum(img,uv-px),b=lum(img,uv+vec2(px.x,-px.y)),d=lum(img,uv+vec2(-px.x,px.y)),e=lum(img,uv+px);"
 "float lo=min(m,min(min(a,b),min(d,e))),hi=max(m,max(max(a,b),max(d,e)));"
 "if(hi-lo<max(.04,hi*.12)){return c;}"
 "vec2 dir=vec2(d+e-a-b,a+d-b-e);float reduce=max((a+b+d+e)*.03125,.0078125);"
 "dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),vec2(-8.),vec2(8.))*px;"
 "vec3 inner=.5*(texture2D(img,uv-dir/6.).rgb+texture2D(img,uv+dir/6.).rgb);"
 "vec3 outer=.5*inner+.25*(texture2D(img,uv-.5*dir).rgb+texture2D(img,uv+.5*dir).rgb);"
 "float y=dot(outer,vec3(.299,.587,.114));return vec4((y<lo||y>hi)?inner:outer,c.a);}"
 "\n"
 "uniform int profile;\n"
 "uniform float amount;\n"
 "uniform vec2 pixel;\n"
 "vec3 sampleLight(sampler2D img,vec2 p){\n"
 " vec3 c=texture2D(img,clamp(p,px*.5,1.-px*.5)).rgb;return c*c;\n"
 "}\n"
 "vec4 panel(sampler2D img){\n"
 " if(profile==0||amount==0.){return resolveAA(img,uv);}\n"
 " bool dx=profile==5;\n"
 " vec2 g=uv*2.-1.;\n"
 " vec2 warp=profile==1?vec2(.026,.038):profile==2?vec2(.016,.024):profile==4?vec2(.006,.009):vec2(0.);\n"
 " vec2 p=.5+.5*g*(1.+warp*amount*g.yx*g.yx);\n"
 " float fall=clamp(dot(g,g)*.5,0.,1.);\n"
 " vec2 x=vec2(pixel.x,0.),y=vec2(0.,pixel.y);\n"
 " vec2 a=1.75*(x+y),b=1.75*(x-y);\n"
 " vec4 base=resolveAA(img,clamp(p,.5*px,1.-.5*px));\n"
 " vec3 c=base.rgb*base.rgb;\n"
 " if(dx){\n"
 "  vec2 shift=vec2(.34,.20)*pixel*g*fall;\n"
 "  c.rb=mix(c.rb,vec2(sampleLight(img,p+shift).r,sampleLight(img,p-shift).b),.75);\n"
 " }\n"
 " vec3 n=.25*(sampleLight(img,p+x)+sampleLight(img,p-x)+sampleLight(img,p+y)+sampleLight(img,p-y));\n"
 " vec3 s=.25*(sampleLight(img,p+a)+sampleLight(img,p-a)+sampleLight(img,p+b)+sampleLight(img,p-b));\n"
 " vec3 light=mix(c,n,dx?.19:profile==2?.34:profile==3?.025:.075);\n"
 " light=mix(light,s,dx?.065:profile==2?.10:profile==3?.008:.023);\n"
 " float level=sqrt(clamp(dot(light,vec3(.2126,.7152,.0722)),0.,1.));\n"
 /* The beam follows the curved image, the phosphors stay fixed on the
    output grid. Keep the two 120 Hz images on exactly the same lattice. */
 " float phase=p.y*(profile==4?480.:540.);\n"
 " float pitch=fwidth(phase);\n"
 " float beam=dx?.018:profile==4?.15:profile==2?.085:profile==3?.21:.135;\n"
 " float contrast=beam*(1.-.72*level)*(1.-smoothstep(.24,.50,pitch));\n"
 " light*=1.-contrast*cos(6.2831853*phase);\n"
 " if(!dx){\n"
 "  vec2 raster=floor(gl_FragCoord.xy);\n"
 "  float slot=profile==3?0.:1.;\n"
 "  float row=mod(floor(raster.y/3.),2.);\n"
 "  float stripe=mod(raster.x+row*slot,3.);\n"
 "  vec3 mask=vec3(1.)-step(vec3(.5),abs(vec3(stripe)-vec3(0.,1.,2.)));\n"
 "  float strength=profile==4?.10:profile==2?.055:profile==3?.145:.095;\n"
 "  float density=smoothstep(720.,1800.,1./pixel.y);\n"
 "  float k=strength*density*(1.-.70*level);\n"
 "  light*=1.+k*(3.*mask-1.);\n"
 "  light*=1.+k*slot*(.35-1.05*step(2.,mod(raster.y,3.)));\n"
 " }\n"
 " light*=1.-(dx?.145:profile==4?.065:profile==2?.075:profile==3?.045:.09)*fall;\n"
 " light=light*(dx?1.12:1.04)/(1.+(dx?.12:.04)*light);\n"
 " vec2 edge=clamp(min(p,1.-p)/max(fwidth(p),vec2(.000001))+.5,0.,1.);\n"
 " return vec4(mix(base.rgb,sqrt(clamp(light,0.,1.)),amount)*edge.x*edge.y,base.a);\n"
 "}\n"};
 GLuint p=glCreateProgram(); GLint ok; char log[1024];
 for(int i=0;i<2;i++){
   GLuint s=glCreateShader(i?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
   const char *entry=twin?
    "uniform sampler2D other;void main(){gl_FragData[0]=panel(img);gl_FragData[1]=panel(other);}":
    "void main(){gl_FragColor=panel(img);}";
   const char *parts[]={src[i],entry};
   glShaderSource(s,i?2:1,parts,NULL);glCompileShader(s);glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
   if(!ok){glGetShaderInfoLog(s,sizeof log,NULL,log);fprintf(stderr,"[fxaa] error %s\n",log);glDeleteShader(s);glDeleteProgram(p);return 0;}
   glAttachShader(p,s);glDeleteShader(s);
 }
 glLinkProgram(p);glGetProgramiv(p,GL_LINK_STATUS,&ok);
 if(!ok){glGetProgramInfoLog(p,sizeof log,NULL,log);fprintf(stderr,"[fxaa] link error %s\n",log);glDeleteProgram(p);return 0;}
 return p;
}
static GLuint twinProgram(void){
 static GLuint program;static int tried;
 if(!tried){tried=1;program=or2_program(1);}
 return program;
}
static void or2_fxaa(GLuint interpolated,int direct){
 static GLuint single,tex;static int init,tw,th;
 if(!init){init=1;single=or2_program(0);if(single)glGenTextures(1,&tex);}
 int twin=direct==2;
 GLuint prog=twin?twinProgram():single;
 if(!prog||!tex)return;
 int w=or2_w,h=or2_h;SDL_GL_GetDrawableSize(g_win.win,&or2_display_w,&or2_display_h);if(or2_display_w<=0||or2_display_h<=0)return;
 GLint read,draw,old,unpack;
 glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
 glGetIntegerv(GL_CURRENT_PROGRAM,&old);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);
 if(!direct)glBindFramebuffer(GL_FRAMEBUFFER,0);
 glPushAttrib(GL_ALL_ATTRIB_BITS);
 if(!direct){glDrawBuffer(GL_BACK);glReadBuffer(GL_BACK);}
 glViewport(0,0,or2_display_w,or2_display_h);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
 glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_FRAMEBUFFER_SRGB);
 glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);
 glColorMask(1,1,1,1);glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
 glActiveTexture(GL_TEXTURE0);
 if(interpolated||or2_resolved)glBindTexture(GL_TEXTURE_2D,interpolated?interpolated:or2_resolved);
 else{
  glBindTexture(GL_TEXTURE_2D,tex);
  if(tw!=w||th!=h){
     tw=w;th=h;pause_texture_setup(tex);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
     glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
     glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
     fprintf(stderr,"[present] source %dx%d\n",w,h);
  }
  glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
 }
 int vw=or2_display_w,vh=or2_display_h;
 if(vw*h>vh*w)vw=vh*w/h;else vh=vw*h/w;
 glViewport((or2_display_w-vw)/2,(or2_display_h-vh)/2,vw,vh);
 if(!direct){glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);}
 if(split_vertical&&!inRace()){
   int safe=vw*9/16;glEnable(GL_SCISSOR_TEST);glScissor((or2_display_w-vw)/2,(or2_display_h-safe)/2,vw,safe);
 }else if(activeRes>=6&&!inRace()){
   int safe=vh*16/9;
   glEnable(GL_SCISSOR_TEST);glScissor((or2_display_w-safe)/2,0,safe,or2_display_h);
 }
 GLint savedSampler=0;
 glUseProgram(prog);glUniform1i(glGetUniformLocation(prog,"flipY"),!!direct);
 if(twin){
  GLint sampler=0;
  glGetIntegeri_v(GL_SAMPLER_BINDING,0,&sampler);
  glGetIntegeri_v(GL_SAMPLER_BINDING,1,&savedSampler);
  glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,or2_resolved);
  glBindSampler(1,sampler);glActiveTexture(GL_TEXTURE0);
  glUniform1i(glGetUniformLocation(prog,"other"),1);
 }
 glUniform1i(glGetUniformLocation(prog,"profile"),current.crt);
 glUniform1f(glGetUniformLocation(prog,"amount"),current.intensity*.1f);
 glUniform2f(glGetUniformLocation(prog,"pixel"),1.f/vw,1.f/vh);
 glUniform1i(glGetUniformLocation(prog,"smoothEdges"),current.aa&&!coast.aa);glUniform2f(glGetUniformLocation(prog,"px"),1.f/w,1.f/h);
 glBegin(GL_QUADS);glVertex2f(-1,-1);glVertex2f(1,-1);glVertex2f(1,1);glVertex2f(-1,1);glEnd();
 if(twin)glBindSampler(1,savedSampler);
 glUseProgram(old);glPopAttrib();glBindFramebuffer(GL_READ_FRAMEBUFFER,read);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw);
}
