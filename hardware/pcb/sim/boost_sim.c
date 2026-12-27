
// Cycle-by-cycle simulation of the EMOBOX 5 V servo supply:
// 18650 cell -> protection FETs (DW01A) -> power-path FET -> power switch FET -> VSW node
// -> TPS61089 boost (constant off-time peak-current control, gm error amp + R17/C11)
// -> +5V node (ceramics + 470 uF electrolytic with ESR) -> servo / speaker load.
// Explicit Euler, dt = 2 ns. Writes a decimated trace (every 2 us) and a summary line.
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
typedef struct { const char*k; double v; } KV;
static double P(int argc,char**argv,const char*k,double d){ for(int i=1;i<argc-1;i++) if(!strcmp(argv[i],k)) return atof(argv[i+1]); return d; }
static const char* PS(int argc,char**argv,const char*k,const char*d){ for(int i=1;i<argc-1;i++) if(!strcmp(argv[i],k)) return argv[i+1]; return d; }
int main(int argc,char**argv){
  double Vocv=P(argc,argv,"-vocv",3.7), Rcell=P(argc,argv,"-rcell",0.05);
  double Rprot=P(argc,argv,"-rprot",0.05), Rpath=P(argc,argv,"-rpath",0.12), Rmisc=P(argc,argv,"-rmisc",0.02);
  double Vtrip=P(argc,argv,"-vtrip",0.15), Ttrip=P(argc,argv,"-ttrip",10e-3);
  double Cin=P(argc,argv,"-cin",25e-6);
  double L=P(argc,argv,"-L",1e-6), DCR=P(argc,argv,"-dcr",0.008), Rls=P(argc,argv,"-rls",0.019), Rhs=P(argc,argv,"-rhs",0.027);
  double fsw=P(argc,argv,"-fsw",500e3), ILIM=P(argc,argv,"-ilim",6.87), tonmin=P(argc,argv,"-tonmin",100e-9);
  double Vref=1.212, R15=180e3, R16=56e3; double kdiv=R16/(R15+R16);
  double gm=P(argc,argv,"-gm",190e-6), Rea=P(argc,argv,"-rea",10e6), R17=P(argc,argv,"-r17",10e3), C11=P(argc,argv,"-c11",10e-9), Cp=P(argc,argv,"-cp",0);
  double Rs=P(argc,argv,"-rs",0.08), V0=P(argc,argv,"-v0",1.4), Vclh=2.3, Vcll=1.4;
  double Cc=P(argc,argv,"-cc",36e-6), Ce=P(argc,argv,"-ce",470e-6), Re=P(argc,argv,"-re",0.2);
  double I33=P(argc,argv,"-i33",0.35);       // 3.3 V rail drawn from VSW (input current of TPS63001), A
  double Ibase=P(argc,argv,"-ibase",0.3);    // +5V idle load, A
  double Istep=P(argc,argv,"-istep",2.7);    // extra +5V load during the event, A
  double tau=P(argc,argv,"-tau",0.0);        // 0: square step; >0: servo start (peak decays to Irun with tau)
  double Irun=P(argc,argv,"-irun",1.0);      // extra load after the start transient (4 servos moving), A
  double tstart=P(argc,argv,"-t0",4e-3), tlen=P(argc,argv,"-tlen",30e-3), Tend=P(argc,argv,"-tend",45e-3);
  double uvlo=2.5;
  const char* out=PS(argc,argv,"-o","trace.csv");
  double dt=2e-9; long N=(long)(Tend/dt); int dec=1000;
  // states
  double vout=5.108, ve=5.108, vin=Vocv-0.05, iL=0, vc11=1.9, vcomp=1.9; int on=1; double tphase=0, toff=0;
  double tover=0; int tripped=0; double ttrip_at=-1;
  double vmin=1e9, vmax=0, vinmin=1e9, ipkmax=0, ibatmax=0, ibat_avg_ev=0; long nev=0; int ilimhits=0; int uvlo_off=0; long ncyc=0;
  // ripple measure window
  FILE*f=fopen(out,"w"); fprintf(f,"t,vout,vin,iL,ibat,iload,vcomp\n");
  // init: settle COMP near steady state
  for(long n=0;n<N;n++){
    double t=n*dt;
    double iload=Ibase;
    if(t>=tstart && t<tstart+tlen){
      if(tau>0){ double x=t-tstart; iload+= Irun + (Istep-Irun)*exp(-x/tau); } else iload+=Istep;
    }
    // load is a current source but it collapses if the rail collapses (servo resistance at stall ~ 5V/0.7A each)
    if(vout<3.0) iload*= vout/3.0;
    // source
    double Rsrc=Rcell+Rprot+Rpath+Rmisc;
    double ibat = tripped? 0.0 : (Vocv-vin)/Rsrc;
    if(ibat<0) ibat=0; // body diodes / no back-feed into the cell during discharge test
    // protection: DW01A senses the drop across the two FETs
    if(!tripped){ if(ibat*Rprot>Vtrip){ tover+=dt; if(tover>=Ttrip){ tripped=1; ttrip_at=t; } } else tover=0; }
    // error amplifier and compensation (COMP node: gm source, Rea to ground, R17-C11 to ground, optional Cp)
    double vfb=vout*kdiv; double iea=gm*(Vref-vfb);
    if(Cp>0){ double dv=(iea - vcomp/Rea - (vcomp-vc11)/R17)/Cp; vcomp+=dv*dt; }
    else { vcomp=(iea + vc11/R17)/(1.0/Rea + 1.0/R17); }
    if(vcomp>Vclh) vcomp=Vclh; if(vcomp<Vcll) vcomp=Vcll;
    vc11 += (vcomp-vc11)/(R17*C11)*dt;
    double ipk=(vcomp-V0)/Rs; if(ipk>ILIM){ ipk=ILIM; }
    int enabled = vin>uvlo; if(!enabled) uvlo_off=1;
    // power stage
    double vsw_out;
    if(!enabled){ on=0; }
    if(on){
      double di=(vin - iL*(DCR+Rls))/L; iL+=di*dt; tphase+=dt;
      if(t>2e-3 && iL>ipkmax) ipkmax=iL;
      if((iL>=ipk && tphase>=tonmin) || iL>=ILIM){ if(iL>=ILIM) ilimhits++; on=0; tphase=0; toff=(vin/5.108)/fsw; if(toff<80e-9) toff=80e-9; }
      vsw_out=0;
    } else {
      double vdrop = iL*(DCR+Rhs);
      double di=(vin - vdrop - vout)/L; iL+=di*dt; tphase+=dt;
      if(iL<0) iL=0;
      vsw_out=iL;
      if(enabled && tphase>=toff){ on=1; tphase=0; if(t>2e-3 && t<3e-3) ncyc++; }
    }
    double iout_sw = on?0.0:iL;
    // input node
    vin += (ibat - iL - I33)/Cin*dt; if(vin<0) vin=0;
    // output node with electrolytic branch
    double ie=(vout-ve)/Re; ve+=ie/Ce*dt;
    vout += (iout_sw - iload - ie)/Cc*dt; if(vout<0) vout=0;
    if(t>2e-3){ if(vout<vmin) vmin=vout; if(vout>vmax) vmax=vout; if(vin<vinmin) vinmin=vin; if(ibat>ibatmax) ibatmax=ibat; }
    if(t>=tstart && t<tstart+tlen){ ibat_avg_ev+=ibat; nev++; }
    if(n%dec==0) fprintf(f,"%.7g,%.6g,%.6g,%.5g,%.5g,%.5g,%.6g\n",t,vout,vin,iL,ibat,iload,vcomp);
  }
  fclose(f);
  printf("{\"vout_min\":%.4f,\"vout_max\":%.4f,\"vin_min\":%.4f,\"ipk_max\":%.3f,\"ibat_max\":%.3f,\"ibat_avg_event\":%.3f,\"ilim_hits\":%d,\"tripped\":%d,\"t_trip_ms\":%.3f,\"uvlo\":%d,\"fsw_khz\":%.1f}\n",
     vmin,vmax,vinmin,ipkmax,ibatmax,nev?ibat_avg_ev/nev:0,ilimhits,tripped,ttrip_at*1e3,uvlo_off,ncyc/1e-3/1e3);
  return 0;
}
