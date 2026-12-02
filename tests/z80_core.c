/* z80_core.c -- Z80 interpreter used ONLY by the tests, as the reference that
 * the translated C routines are compared against. It is never linked into the
 * game. Adapted from the core written for the Bomb Jack port. */
#include "z80.h"

/* --- flags --- */
#define SF 0x80
#define ZF 0x40
#define YF 0x20   /* copy of bit 5 */
#define HF 0x10
#define XF 0x08   /* copy of bit 3 */
#define PF 0x04
#define NF 0x02
#define CF 0x01

/* --- register pairs (c = pointer to the cpu) --- */
#define BC  (((uint16_t)c->b<<8)|c->c)
#define DE  (((uint16_t)c->d<<8)|c->e)
#define HL  (((uint16_t)c->h<<8)|c->l)
#define AF  (((uint16_t)c->a<<8)|c->f)
#define SET_BC(v) do{ c->b=(uint8_t)((v)>>8); c->c=(uint8_t)(v);}while(0)
#define SET_DE(v) do{ c->d=(uint8_t)((v)>>8); c->e=(uint8_t)(v);}while(0)
#define SET_HL(v) do{ c->h=(uint8_t)((v)>>8); c->l=(uint8_t)(v);}while(0)
#define SET_AF(v) do{ c->a=(uint8_t)((v)>>8); c->f=(uint8_t)(v);}while(0)

static uint8_t parity[256];
static int parity_ready = 0;
static void build_parity(void){
    for(int i=0;i<256;i++){ int p=0,x=i; while(x){p^=1;x&=x-1;} parity[i]=p?0:PF; }
    parity_ready=1;
}

/* --- memory/IO access (the bus is set per CPU) --- */
static inline uint8_t rd(z80_t*c,uint16_t a){
    return c->mem_rd(c->ctx,a);
}
static inline void wr(z80_t*c,uint16_t a,uint8_t v){
    c->mem_wr(c->ctx,a,v);
}
static inline uint8_t fetch(z80_t*c){ return rd(c,c->pc++); }
static inline uint16_t fetch16(z80_t*c){ uint8_t lo=fetch(c); uint8_t hi=fetch(c); return lo|(hi<<8); }
static inline uint8_t io_in(z80_t*c,uint16_t a){ return c->io_rd ? c->io_rd(c->ctx,a) : 0xff; }
static inline void    io_out(z80_t*c,uint16_t a,uint8_t v){ if(c->io_wr) c->io_wr(c->ctx,a,v); }

static inline void push(z80_t*c,uint16_t v){ c->sp--; wr(c,c->sp,(uint8_t)(v>>8)); c->sp--; wr(c,c->sp,(uint8_t)v); }
static inline uint16_t pop(z80_t*c){ uint8_t lo=rd(c,c->sp++); uint8_t hi=rd(c,c->sp++); return lo|(hi<<8); }

/* --- 8-bit ALU (these update f) --- */
static void add8(z80_t*c,uint8_t v){
    unsigned r=c->a+v; uint8_t res=(uint8_t)r;
    c->f=(res&(SF|YF|XF))|(res?0:ZF)|(((c->a^v^res)&HF))|
         ((((c->a^v^0x80)&(v^res))>>5)&PF)|((r>>8)&CF);
    c->a=res;
}
static void adc8(z80_t*c,uint8_t v){
    unsigned carry=c->f&CF; unsigned r=c->a+v+carry; uint8_t res=(uint8_t)r;
    c->f=(res&(SF|YF|XF))|(res?0:ZF)|(((c->a^v^res)&HF))|
         ((((c->a^v^0x80)&(v^res))>>5)&PF)|((r>>8)&CF);
    c->a=res;
}
static void sub8(z80_t*c,uint8_t v){
    unsigned r=c->a-v; uint8_t res=(uint8_t)r;
    c->f=(res&(SF|YF|XF))|(res?0:ZF)|NF|(((c->a^v^res)&HF))|
         ((((c->a^v)&(c->a^res))>>5)&PF)|((r>>8)&CF);
    c->a=res;
}
static void sbc8(z80_t*c,uint8_t v){
    unsigned carry=c->f&CF; unsigned r=c->a-v-carry; uint8_t res=(uint8_t)r;
    c->f=(res&(SF|YF|XF))|(res?0:ZF)|NF|(((c->a^v^res)&HF))|
         ((((c->a^v)&(c->a^res))>>5)&PF)|((r>>8)&CF);
    c->a=res;
}
static void and8(z80_t*c,uint8_t v){ c->a&=v; c->f=(c->a&(SF|YF|XF))|(c->a?0:ZF)|HF|parity[c->a]; }
static void or8 (z80_t*c,uint8_t v){ c->a|=v; c->f=(c->a&(SF|YF|XF))|(c->a?0:ZF)|parity[c->a]; }
static void xor8(z80_t*c,uint8_t v){ c->a^=v; c->f=(c->a&(SF|YF|XF))|(c->a?0:ZF)|parity[c->a]; }
static void cp8 (z80_t*c,uint8_t v){
    unsigned r=c->a-v; uint8_t res=(uint8_t)r;
    c->f=(res&SF)|(res?0:ZF)|NF|(((c->a^v^res)&HF))|
         ((((c->a^v)&(c->a^res))>>5)&PF)|((r>>8)&CF)|(v&(YF|XF));
}
static uint8_t inc8(z80_t*c,uint8_t v){
    uint8_t res=v+1;
    c->f=(c->f&CF)|(res&(SF|YF|XF))|(res?0:ZF)|((res&0x0f)?0:HF)|((res==0x80)?PF:0);
    return res;
}
static uint8_t dec8(z80_t*c,uint8_t v){
    uint8_t res=v-1;
    c->f=(c->f&CF)|(res&(SF|YF|XF))|(res?0:ZF)|NF|(((res&0x0f)==0x0f)?HF:0)|((res==0x7f)?PF:0);
    return res;
}
/* --- 16-bit ALU --- */
static uint16_t add16(z80_t*c,uint16_t a,uint16_t b){
    unsigned r=a+b; uint16_t res=(uint16_t)r;
    c->f=(c->f&(SF|ZF|PF))|(((a^b^res)>>8)&HF)|((r>>16)&CF)|((res>>8)&(YF|XF));
    return res;
}
static uint16_t adc16(z80_t*c,uint16_t a,uint16_t b){
    unsigned carry=c->f&CF; unsigned r=a+b+carry; uint16_t res=(uint16_t)r;
    c->f=((res>>8)&(SF|YF|XF))|(res?0:ZF)|(((a^b^res)>>8)&HF)|
         ((((a^b^0x8000)&(b^res))>>13)&PF)|((r>>16)&CF);
    return res;
}
static uint16_t sbc16(z80_t*c,uint16_t a,uint16_t b){
    unsigned carry=c->f&CF; unsigned r=a-b-carry; uint16_t res=(uint16_t)r;
    c->f=((res>>8)&(SF|YF|XF))|(res?0:ZF)|NF|(((a^b^res)>>8)&HF)|
         ((((a^b)&(a^res))>>13)&PF)|((r>>16)&CF);
    return res;
}

/* --- rotates/shifts (return the result and set the flags) --- */
static uint8_t do_rot(z80_t*c,int op,uint8_t v){
    uint8_t r=0, cy=0;
    switch(op){
        case 0: cy=v>>7; r=(v<<1)|cy; break;              /* rlc */
        case 1: cy=v&1;  r=(v>>1)|(cy<<7); break;         /* rrc */
        case 2: cy=v>>7; r=(v<<1)|(c->f&CF); break;       /* rl  */
        case 3: cy=v&1;  r=(v>>1)|((c->f&CF)<<7); break;  /* rr  */
        case 4: cy=v>>7; r=v<<1; break;                   /* sla */
        case 5: cy=v&1;  r=(v>>1)|(v&0x80); break;        /* sra */
        case 6: cy=v>>7; r=(v<<1)|1; break;               /* sll (undocumented) */
        case 7: cy=v&1;  r=v>>1; break;                   /* srl */
    }
    c->f=(r&(SF|YF|XF))|(r?0:ZF)|parity[r]|cy;
    return r;
}

/* accumulator rotates (different flags) */
static void rlca(z80_t*c){ uint8_t cy=c->a>>7; c->a=(c->a<<1)|cy; c->f=(c->f&(SF|ZF|PF))|(c->a&(YF|XF))|cy; }
static void rrca(z80_t*c){ uint8_t cy=c->a&1; c->a=(c->a>>1)|(cy<<7); c->f=(c->f&(SF|ZF|PF))|(c->a&(YF|XF))|cy; }
static void rla (z80_t*c){ uint8_t cy=c->a>>7; c->a=(c->a<<1)|(c->f&CF); c->f=(c->f&(SF|ZF|PF))|(c->a&(YF|XF))|cy; }
static void rra (z80_t*c){ uint8_t cy=c->a&1; c->a=(c->a>>1)|((c->f&CF)<<7); c->f=(c->f&(SF|ZF|PF))|(c->a&(YF|XF))|cy; }

static void daa(z80_t*c){
    uint8_t a=c->a, adj=0, carry=c->f&CF;
    if((c->f&HF)||((a&0x0f)>9)) adj|=0x06;
    if(carry||(a>0x99)){ adj|=0x60; carry=CF; } else carry=0;
    if(c->f&NF) a-=adj; else a+=adj;
    c->f=(a&(SF|YF|XF))|(a?0:ZF)|parity[a]|(c->f&NF)|carry|
         (((c->a^a)&HF));
    c->a=a;
}

static void bit_test(z80_t*c,int b,uint8_t v){
    uint8_t r=v&(1<<b);
    c->f=(c->f&CF)|HF|(r?0:(ZF|PF))|(r&SF)|(v&(YF|XF));
}

/* --- conditions cc[0..7]: nz,z,nc,c,po,pe,p,m --- */
static int cond(z80_t*c,int y){
    switch(y){
        case 0: return !(c->f&ZF); case 1: return c->f&ZF;
        case 2: return !(c->f&CF); case 3: return c->f&CF;
        case 4: return !(c->f&PF); case 5: return c->f&PF;
        case 6: return !(c->f&SF); case 7: return c->f&SF;
    }
    return 0;
}

/* access to register r[z] (6 = (HL)) for non-indexed instructions */
static uint8_t get_r(z80_t*c,int z){
    switch(z){case 0:return c->b;case 1:return c->c;case 2:return c->d;case 3:return c->e;
              case 4:return c->h;case 5:return c->l;case 6:return rd(c,HL);default:return c->a;}
}
static void set_r(z80_t*c,int z,uint8_t v){
    switch(z){case 0:c->b=v;break;case 1:c->c=v;break;case 2:c->d=v;break;case 3:c->e=v;break;
              case 4:c->h=v;break;case 5:c->l=v;break;case 6:wr(c,HL,v);break;default:c->a=v;break;}
}

/* ============== CB prefix ============== */
static int exec_cb(z80_t*c){
    uint8_t op=fetch(c); int x=op>>6,y=(op>>3)&7,z=op&7;
    uint8_t v=get_r(c,z);
    if(x==0){ set_r(c,z,do_rot(c,y,v)); }
    else if(x==1){ bit_test(c,y,v); }
    else if(x==2){ set_r(c,z,v&~(1<<y)); }
    else { set_r(c,z,v|(1<<y)); }
    return (z==6)?15:8;
}

/* ============== ED prefix ============== */
static int exec_ed(z80_t*c){
    uint8_t op=fetch(c); int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,q=y&1;
    if(x==1){
        switch(z){
        case 0:{ uint8_t v=io_in(c,BC); if(y!=6){ set_r(c,y,v);} c->f=(c->f&CF)|(v&(SF|YF|XF))|(v?0:ZF)|parity[v]; return 12; }
        case 1:{ io_out(c,BC,(y==6)?0:get_r(c,y)); return 12; }
        case 2:{ uint16_t hl=HL;
                 if(q==0){ hl=sbc16(c,hl,(p==0?BC:p==1?DE:p==2?hl:c->sp)); }
                 else { hl=adc16(c,hl,(p==0?BC:p==1?DE:p==2?hl:c->sp)); }
                 SET_HL(hl); return 15; }
        case 3:{ uint16_t nn=fetch16(c); uint16_t v=(p==0?BC:p==1?DE:p==2?HL:c->sp);
                 if(q==0){ wr(c,nn,(uint8_t)v); wr(c,nn+1,(uint8_t)(v>>8)); }
                 else { uint16_t r=rd(c,nn)|(rd(c,nn+1)<<8);
                        if(p==0)SET_BC(r);else if(p==1)SET_DE(r);else if(p==2)SET_HL(r);else c->sp=r; }
                 return 20; }
        case 4:{ uint8_t a=c->a; c->a=0; sub8(c,a); return 8; } /* neg */
        case 5:{ c->iff1=c->iff2; c->pc=pop(c); return 14; }    /* retn/reti */
        case 6:{ c->im=(y==0||y==4)?0:(y==1||y==5)?0:(y==2||y==6)?1:2; return 8; }
        case 7:{
            if(y==0){ c->i=c->a; }
            else if(y==1){ c->r=c->a; }
            else if(y==2){ c->a=c->i; c->f=(c->f&CF)|(c->a&(SF|YF|XF))|(c->a?0:ZF)|(c->iff2?PF:0); }
            else if(y==3){ c->a=c->r; c->f=(c->f&CF)|(c->a&(SF|YF|XF))|(c->a?0:ZF)|(c->iff2?PF:0); }
            else if(y==4){ /* rrd */ uint8_t m=rd(c,HL); wr(c,HL,(uint8_t)((m>>4)|(c->a<<4)));
                 c->a=(c->a&0xf0)|(m&0x0f); c->f=(c->f&CF)|(c->a&(SF|YF|XF))|(c->a?0:ZF)|parity[c->a]; return 18; }
            else if(y==5){ /* rld */ uint8_t m=rd(c,HL); wr(c,HL,(uint8_t)((m<<4)|(c->a&0x0f)));
                 c->a=(c->a&0xf0)|(m>>4); c->f=(c->f&CF)|(c->a&(SF|YF|XF))|(c->a?0:ZF)|parity[c->a]; return 18; }
            return 9; }
        }
    }
    if(x==2 && z<=3 && y>=4){
        /* block instructions */
        int inc = (y&1)?-1:1;      /* y=4/6 ->+1 (i), y=5/7 ->-1 (d) */
        int rep = (y>=6);          /* y=6/7 repeat */
        switch(z){
        case 0:{ /* ldi/ldd/ldir/lddr */ uint8_t v=rd(c,HL); wr(c,DE,v);
            SET_HL(HL+inc); SET_DE(DE+inc); SET_BC(BC-1);
            uint8_t n=c->a+v; c->f=(c->f&(SF|ZF|CF))|((n&0x02)?YF:0)|((n&0x08)?XF:0)|(BC?PF:0);
            if(rep&&BC){ c->pc-=2; return 21; } return 16; }
        case 1:{ /* cpi/cpd/cpir/cpdr */ uint8_t v=rd(c,HL); uint8_t r=c->a-v;
            SET_HL(HL+inc); SET_BC(BC-1);
            uint8_t hf=((c->a^v^r)&HF);
            uint8_t n=r-((hf)?1:0);
            c->f=(c->f&CF)|NF|(r&SF)|(r?0:ZF)|hf|((n&0x02)?YF:0)|((n&0x08)?XF:0)|(BC?PF:0);
            if(rep&&BC&&r){ c->pc-=2; return 21; } return 16; }
        case 2:{ /* ini/ind/inir/indr */ uint8_t v=io_in(c,BC); wr(c,HL,v);
            SET_HL(HL+inc); c->b--; c->f=(c->b?0:ZF)|NF;
            if(rep&&c->b){ c->pc-=2; return 21; } return 16; }
        case 3:{ /* outi/outd/otir/otdr */ uint8_t v=rd(c,HL); io_out(c,BC,v);
            SET_HL(HL+inc); c->b--; c->f=(c->b?0:ZF)|NF;
            if(rep&&c->b){ c->pc-=2; return 21; } return 16; }
        }
    }
    return 8; /* invalid ED: NOP */
}

/* ============== DD/FD prefixes (IX/IY) ============== */
static int exec_index(z80_t*c,uint16_t*ir){
    uint8_t op=fetch(c);
    uint8_t irh=(uint8_t)(*ir>>8), irl=(uint8_t)(*ir);
    int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,q=y&1;
    (void)p; (void)q;

    /* DDCB/FDCB: displacement + opcode, works on (IX+d) */
    if(op==0xCB){
        int8_t d=(int8_t)fetch(c); uint8_t sub=fetch(c);
        uint16_t addr=*ir+d; uint8_t v=rd(c,addr);
        int xx=sub>>6,yy=(sub>>3)&7,zz=sub&7;
        uint8_t res=v;
        if(xx==0){ res=do_rot(c,yy,v); wr(c,addr,res); if(zz!=6) set_r(c,zz,res); }
        else if(xx==1){ bit_test(c,yy,v); c->f=(c->f&~(YF|XF))|((addr>>8)&(YF|XF)); }
        else if(xx==2){ res=v&~(1<<yy); wr(c,addr,res); if(zz!=6) set_r(c,zz,res); }
        else { res=v|(1<<yy); wr(c,addr,res); if(zz!=6) set_r(c,zz,res); }
        return 20;
    }

    /* helper: (IX+d) effective address and read/write */
    #define IDX_ADDR() (*ir + (int8_t)fetch(c))

    switch(op){
        /* add ix,rr */
        case 0x09: *ir=add16(c,*ir,BC); return 15;
        case 0x19: *ir=add16(c,*ir,DE); return 15;
        case 0x29: *ir=add16(c,*ir,*ir); return 15;
        case 0x39: *ir=add16(c,*ir,c->sp); return 15;
        /* ld ix,nn / ld (nn),ix / ld ix,(nn) */
        case 0x21: *ir=fetch16(c); return 14;
        case 0x22:{ uint16_t nn=fetch16(c); wr(c,nn,(uint8_t)*ir); wr(c,nn+1,(uint8_t)(*ir>>8)); return 20; }
        case 0x2A:{ uint16_t nn=fetch16(c); *ir=rd(c,nn)|(rd(c,nn+1)<<8); return 20; }
        case 0x23: (*ir)++; return 10;
        case 0x2B: (*ir)--; return 10;
        /* inc/dec ixh/ixl */
        case 0x24: irh=inc8(c,irh); *ir=(irh<<8)|irl; return 8;
        case 0x25: irh=dec8(c,irh); *ir=(irh<<8)|irl; return 8;
        case 0x2C: irl=inc8(c,irl); *ir=(irh<<8)|irl; return 8;
        case 0x2D: irl=dec8(c,irl); *ir=(irh<<8)|irl; return 8;
        case 0x26: irh=fetch(c); *ir=(irh<<8)|irl; return 11;
        case 0x2E: irl=fetch(c); *ir=(irh<<8)|irl; return 11;
        /* inc/dec/ld (ix+d),n */
        case 0x34:{ uint16_t a=IDX_ADDR(); wr(c,a,inc8(c,rd(c,a))); return 23; }
        case 0x35:{ uint16_t a=IDX_ADDR(); wr(c,a,dec8(c,rd(c,a))); return 23; }
        case 0x36:{ uint16_t a=IDX_ADDR(); wr(c,a,fetch(c)); return 19; }
        case 0xE1: *ir=pop(c); return 14;          /* pop ix */
        case 0xE5: push(c,*ir); return 15;         /* push ix */
        case 0xE9: c->pc=*ir; return 8;            /* jp (ix) */
        case 0xE3:{ uint16_t t=rd(c,c->sp)|(rd(c,c->sp+1)<<8); wr(c,c->sp,(uint8_t)*ir); wr(c,c->sp+1,(uint8_t)(*ir>>8)); *ir=t; return 23; }
        case 0xF9: c->sp=*ir; return 10;           /* ld sp,ix */
    }

    /* ld r,(ix+d) / ld (ix+d),r / ld r,r' with ixh/ixl (x=1) */
    if(x==1){
        if(y==6 && z==6){ c->halted=1; return 4; }                       /* halt */
        if(y==6){ uint16_t a=IDX_ADDR(); wr(c,a,get_r(c,z)); return 19; }  /* (ix+d),r (plain r) */
        if(z==6){ uint16_t a=IDX_ADDR(); set_r(c,y,rd(c,a)); return 19; }  /* r,(ix+d) (plain r) */
        /* ld r,r' without (ix+d): h/l become ixh/ixl */
        uint8_t src = (z==4)?(uint8_t)(*ir>>8):(z==5)?(uint8_t)(*ir):get_r(c,z);
        if(y==4)      *ir=(*ir & 0x00ff)|((uint16_t)src<<8);
        else if(y==5) *ir=(*ir & 0xff00)|src;
        else          set_r(c,y,src);
        return 8;
    }
    /* alu with (ix+d) or with ixh/ixl */
    if(x==2){
        uint8_t v;
        if(z==6){ uint16_t a=IDX_ADDR(); v=rd(c,a); }
        else v=(z==4)?(uint8_t)(*ir>>8):(z==5)?(uint8_t)(*ir):get_r(c,z);
        switch(y){case 0:add8(c,v);break;case 1:adc8(c,v);break;case 2:sub8(c,v);break;
                  case 3:sbc8(c,v);break;case 4:and8(c,v);break;case 5:xor8(c,v);break;
                  case 6:or8(c,v);break;default:cp8(c,v);break;}
        return (z==6)?19:8;
    }
    /* anything else: run as if the prefix were not there (fallback) */
    c->pc--; /* hand the opcode back to the main decoder */
    extern int z80_step_main(z80_t*,uint8_t);
    return z80_step_main(c,fetch(c));
    #undef IDX_ADDR
}

/* ============== main decoder ============== */
int z80_step_main(z80_t*c,uint8_t op){
    int x=op>>6,y=(op>>3)&7,z=op&7,p=y>>1,q=y&1;
    switch(x){
    case 0:
        switch(z){
        case 0:
            if(y==0) return 4;                                   /* nop */
            if(y==1){ uint8_t t; t=c->a;c->a=c->a2;c->a2=t; t=c->f;c->f=c->f2;c->f2=t; return 4; } /* ex af,af' */
            if(y==2){ int8_t d=(int8_t)fetch(c); if(--c->b){ c->pc+=d; return 13; } return 8; }    /* djnz */
            if(y==3){ int8_t d=(int8_t)fetch(c); c->pc+=d; return 12; }                             /* jr */
            { int8_t d=(int8_t)fetch(c); if(cond(c,y-4)){ c->pc+=d; return 12; } return 7; }        /* jr cc */
        case 1:
            if(q==0){ uint16_t nn=fetch16(c); if(p==0)SET_BC(nn);else if(p==1)SET_DE(nn);else if(p==2)SET_HL(nn);else c->sp=nn; return 10; }
            { uint16_t hl=add16(c,HL,(p==0?BC:p==1?DE:p==2?HL:c->sp)); SET_HL(hl); return 11; }
        case 2:
            if(q==0){
                if(p==0){ wr(c,BC,c->a); } else if(p==1){ wr(c,DE,c->a); }
                else if(p==2){ uint16_t nn=fetch16(c); wr(c,nn,c->l); wr(c,nn+1,c->h); return 16; }
                else { uint16_t nn=fetch16(c); wr(c,nn,c->a); return 13; }
                return 7;
            } else {
                if(p==0){ c->a=rd(c,BC); } else if(p==1){ c->a=rd(c,DE); }
                else if(p==2){ uint16_t nn=fetch16(c); c->l=rd(c,nn); c->h=rd(c,nn+1); return 16; }
                else { uint16_t nn=fetch16(c); c->a=rd(c,nn); return 13; }
                return 7;
            }
        case 3:
            if(q==0){ if(p==0)SET_BC(BC+1);else if(p==1)SET_DE(DE+1);else if(p==2)SET_HL(HL+1);else c->sp++; }
            else    { if(p==0)SET_BC(BC-1);else if(p==1)SET_DE(DE-1);else if(p==2)SET_HL(HL-1);else c->sp--; }
            return 6;
        case 4: set_r(c,y,inc8(c,get_r(c,y))); return (y==6)?11:4;
        case 5: set_r(c,y,dec8(c,get_r(c,y))); return (y==6)?11:4;
        case 6: set_r(c,y,fetch(c)); return (y==6)?10:7;
        case 7:
            switch(y){case 0:rlca(c);break;case 1:rrca(c);break;case 2:rla(c);break;case 3:rra(c);break;
                      case 4:daa(c);break;case 5:c->a=~c->a; c->f=(c->f&(SF|ZF|PF|CF))|HF|NF|(c->a&(YF|XF));break;
                      case 6:c->f=(c->f&(SF|ZF|PF))|CF|(c->a&(YF|XF));break;
                      default:c->f=(c->f&(SF|ZF|PF))|((c->f&CF)?HF:0)|((c->f&CF)^CF)|(c->a&(YF|XF));break;}
            return 4;
        }
        break;
    case 1:
        if(y==6&&z==6){ c->halted=1; return 4; }                 /* halt */
        set_r(c,y,get_r(c,z)); return (y==6||z==6)?7:4;
    case 2:{
        uint8_t v=get_r(c,z);
        switch(y){case 0:add8(c,v);break;case 1:adc8(c,v);break;case 2:sub8(c,v);break;
                  case 3:sbc8(c,v);break;case 4:and8(c,v);break;case 5:xor8(c,v);break;
                  case 6:or8(c,v);break;default:cp8(c,v);break;}
        return (z==6)?7:4; }
    case 3:
        switch(z){
        case 0: if(cond(c,y)){ c->pc=pop(c); return 11; } return 5;   /* ret cc */
        case 1:
            if(q==0){ uint16_t v=pop(c); if(p==0)SET_BC(v);else if(p==1)SET_DE(v);else if(p==2)SET_HL(v);else SET_AF(v); return 10; }
            if(p==0){ c->pc=pop(c); return 10; }                       /* ret */
            if(p==1){ uint8_t t; t=c->b;c->b=c->b2;c->b2=t; t=c->c;c->c=c->c2;c->c2=t;
                      t=c->d;c->d=c->d2;c->d2=t; t=c->e;c->e=c->e2;c->e2=t;
                      t=c->h;c->h=c->h2;c->h2=t; t=c->l;c->l=c->l2;c->l2=t; return 4; } /* exx */
            if(p==2){ c->pc=HL; return 4; }                            /* jp (hl) */
            c->sp=HL; return 6;                                        /* ld sp,hl */
        case 2:{ uint16_t nn=fetch16(c); if(cond(c,y)) c->pc=nn; return 10; } /* jp cc,nn */
        case 3:
            if(y==0){ c->pc=fetch16(c); return 10; }                   /* jp nn */
            if(y==1) return exec_cb(c);
            if(y==2){ io_out(c,fetch(c),c->a); return 11; }            /* out (n),a */
            if(y==3){ c->a=io_in(c,fetch(c)); return 11; }             /* in a,(n) */
            if(y==4){ uint16_t t=rd(c,c->sp)|(rd(c,c->sp+1)<<8); wr(c,c->sp,c->l); wr(c,c->sp+1,c->h); SET_HL(t); return 19; } /* ex (sp),hl */
            if(y==5){ uint8_t t; t=c->d;c->d=c->h;c->h=t; t=c->e;c->e=c->l;c->l=t; return 4; } /* ex de,hl */
            if(y==6){ c->iff1=c->iff2=0; return 4; }                   /* di */
            c->iff1=c->iff2=1; return 4;                               /* ei */
        case 4:{ uint16_t nn=fetch16(c); if(cond(c,y)){ push(c,c->pc); c->pc=nn; return 17; } return 10; } /* call cc */
        case 5:
            if(q==0){ push(c,(p==0?BC:p==1?DE:p==2?HL:AF)); return 11; }
            if(p==0){ uint16_t nn=fetch16(c); push(c,c->pc); c->pc=nn; return 17; } /* call nn */
            if(p==1) return exec_index(c,&c->ix);
            if(p==2) return exec_ed(c);
            return exec_index(c,&c->iy);
        case 6:{ uint8_t v=fetch(c);
            switch(y){case 0:add8(c,v);break;case 1:adc8(c,v);break;case 2:sub8(c,v);break;
                      case 3:sbc8(c,v);break;case 4:and8(c,v);break;case 5:xor8(c,v);break;
                      case 6:or8(c,v);break;default:cp8(c,v);break;} return 7; }
        case 7: push(c,c->pc); c->pc=y*8; return 11;                   /* rst */
        }
        break;
    }
    return 4;
}

/* ============== public API ============== */
void z80_reset(z80_t*c){
    if(!parity_ready) build_parity();
    c->pc=0; c->sp=0xffff; c->a=c->f=0xff; /* AF=FFFF after reset */
    c->b=c->c=c->d=c->e=c->h=c->l=0;
    c->ix=c->iy=0xffff; c->i=c->r=0; c->im=0;
    c->iff1=c->iff2=0; c->halted=0; c->nmi_pending=false; c->cycles=0;
}

void z80_nmi(z80_t*c){ c->nmi_pending=true; }

int z80_exec(z80_t*c,int cycles){
    if(!parity_ready) build_parity();
    int done=0;
    while(done<cycles){
        /* NMI: has priority, non-maskable */
        if(c->nmi_pending){
            c->nmi_pending=false; c->halted=0;
            c->iff2=c->iff1; c->iff1=0;
            push(c,c->pc); c->pc=0x0066;
            done+=11; continue;
        }
        if(c->halted){ done+=4; continue; }
        c->r=(c->r&0x80)|((c->r+1)&0x7f);
        uint8_t op=fetch(c);
        done += z80_step_main(c,op);
    }
    c->cycles+=done;
    return done;
}

/* Execute exactly one instruction. */
void z80_step(z80_t*c){
    if(!parity_ready) build_parity();
    uint8_t op=fetch(c);
    c->cycles+=z80_step_main(c,op);
}
