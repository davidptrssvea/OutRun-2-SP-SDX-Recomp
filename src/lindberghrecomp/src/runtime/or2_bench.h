/* Summarise only while paused. The peer publishes a complete sample
   before advancing count. Skip menu time and never allocate on a race tick. */
static int benchWindow;
static int benchCompare(const void *p,const void *q){
 unsigned a=*(const unsigned*)p,b=*(const unsigned*)q;
 return (a>b)-(a<b);
}
static void benchPanel(HDC dc,HFONT item,HFONT hint,COLORREF ice,COLORREF gold,COLORREF white){
 static unsigned sorted[VS_SAMPLES];
 const wchar_t *head[]={L"SEAT",L"SEC",L"FPS",L"P99 ms",L"MAX ms",L"MISSED"};
 int x[]={45,128,222,327,435,558};
 pause_text(dc,hint,34,98,row==0?flowHint():row==1?syncHint():row==2?L"First 75 s of driving, excluding pauses":row==3?L"Clear results for both cars":L"Save and return to Pit stop",ice);
 for(int j=0;j<6;j++)pause_text(dc,hint,x[j],144,head[j],ice);
 for(int k=0;k<2;k++){
  SeatTimings *a=&pair->timings[k];
  LONG n=InterlockedCompareExchange(&a->count,0,0);
  unsigned total=0,miss=0,m=0,hz=current.refresh?120:60;
  int y=176+k*50;
  pause_fill(dc,34,y,630,44,RGB(34,40,79));
  pause_text(dc,item,45,y+6,k?L"P2":L"P1",gold);
  for(int j=0;j<n&&j<VS_SAMPLES&&total<(benchWindow?10000000u:75000000u);j++){
   unsigned t=a->us[benchWindow==2?n-j-1:j];
   total+=t;sorted[m++]=t;
   unsigned slots=(unsigned)(((Uint64)t*hz+500000)/1000000);
   if(slots>1)miss+=slots-1;
  }
  if(!total){pause_text(dc,hint,128,y+10,L"Start driving to measure",ice);continue;}
  qsort(sorted,m,sizeof *sorted,benchCompare);
  double values[]={total*.000001,m*1000000./total,sorted[(m*99+99)/100-1]*.001,sorted[m-1]*.001,miss};
  for(int j=0;j<5;j++){
   wchar_t text[32];swprintf(text,32,j==4?L"%.0f":j>1?L"%.2f":L"%.1f",values[j]);
   pause_text(dc,item,x[j+1],y+6,text,white);
  }
 }
 pause_text(dc,hint,44,291,split_vertical?L"Vertical  /  1920 x 2160 per car":L"Horizontal  /  3840 x 1080 per car",gold);
 pause_text(dc,hint,44,313,L"Present return times    /    Estimated missed intervals",ice);
}
