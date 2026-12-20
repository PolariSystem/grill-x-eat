// MHGU 1.4.0. Forge returns a structure by value (hidden result pointer).
// The loader owns the hooks for the lifetime of this plugin.
typedef struct { unsigned data[16]; } Hook;
extern Hook forge_hook_create(void *,void *,void **);
typedef int (*Amount)(Addr,unsigned);
static Amount amount;
static Unary turn,order,raise_meat;
static unsigned (*village_music)(Addr,unsigned);
static bool in_spit_order;
static Addr owner;
static bool can_eat(Addr h) {
    Addr sys=SLOT(SYSTEM), k=SLOT(KITCHEN);
    return valid(h) && valid(k) && !U8(k+0x1F) && !U8(k+0x1C) &&
           hunter_in_area(sys,U8(h+AREA))==h && grill_selected(h);
}
static int count_meat(Addr h,unsigned id) {
    unsigned ret=(Addr)__builtin_return_address(0)-base;
    int n=amount(h,id);
    // Only the BBQ branches of the HUD and use check. All other callers
    // (especially inventory transactions) get the true raw meat count.
    if (grill_hooks && id==45 && !n && (ret==0x2F8C28 || ret==0x2F9FC8) && can_eat(h)) return 1;
    return n;
}

typedef void (*Call)(Addr,unsigned,unsigned,unsigned);
typedef void (*Pair)(Addr,unsigned);
typedef void (*Triple)(Addr,unsigned,unsigned);
enum { BBQ_SOUND = 0x1896F5C };
enum { FREE, SETUP, CHOICE, ROAST, ORDER, READY, AUTO, LIFT, DONE, CANCEL };
static unsigned step,buttons,choice,area,dish,sauce,pay;
static bool action(Addr h,unsigned id) { return U16(h+0x2506)==1 && U16(h+0x250a)==id; }
// Action 70 has already created the fire, spit and meat. Gate entry into
// 71 before its first tick starts music and the cooking clock.
static void on_turn(Addr h) {
    if (!grill_hooks) {turn(h);return;}
    if (!owner && !svc.system && !U8(h+5) && action(h,71) && hunter_in_area(SLOT(SYSTEM),U8(h+AREA))==h && grill_selected(h)) {
        owner=h; step=SETUP; area=U8(h+AREA);
        choice=amount(h,45)<=0;
        forge_log(INFO,"[BBQ] choice act=%u id=%u raw=%d",U16(h+0x250a),U16(h+0x2520),amount(h,45));
    }
    if (h!=owner || (step==ROAST && !svc.system)) { turn(h);return; }
    if (step==CANCEL && !svc.system) {
        ((OpenWindow)(base+0x2B6E94))(h,0,4,0,0);
        return;
    }
    if (step!=AUTO) return;
    // Quality 2 is set by the game's own timing and skill logic.
    // Take only the sound and victory action, never the item exchange.
    if(word(h+0x32d8)==2) {
        step=LIFT;
        // Use the same sound manager as the native start (0x2D5264)
        // and perfect finish (0x2D55E0) so the result ends the spit song.
        Addr sound=SLOT(BBQ_SOUND);
        if(valid(sound)) ((Triple)(base+0x4eef00))(sound,0x82,0);
        ((Call)(base+0x2831e0))(h,1,0x48,0);
        forge_log(INFO,"[BBQ] perfect");
        return;
    }
    // Mask manual stop only for this call. Let damage interrupt normally.
    unsigned a=word(h+0x1414);
    PTR(h+0x1414)=a&~512u;
    turn(h);
    PTR(h+0x1414)|=a&512u;
}
static void on_raise(Addr h) {
    if (h==owner && step==LIFT && U8(h+5)==1 && ((unsigned(*)(Addr))(base+0x950bcc))(h+0x4b0)==1) {
        step=DONE;
        forge_log(INFO,"[BBQ] finished lift");
    }
    raise_meat(h);
}
static void close_order(Addr w) {
    if(word(word(w)+0x40)!=base+0x7310b8)return;
    ((Unary)(base+0x7310b8))(w);
}
static bool painted;
static void native_panel(Addr w) {
    Addr list=word(w+0x34);
    Addr p=valid(list)?word(list+16):0;
    if(!valid(p) || word(p)!=base+0x1771064 || !valid(word(p+0x24))) {
        step=CANCEL;return;
    }
    Addr layout=word(p+0x24);
    if(!painted){
        // Native two-row variant of the kitchen confirmation panel.
        for(unsigned i=0;i<8;i++) ((Pair)(base+0x65cbc4))(w,i);
        ((Call)(base+0x54edec))(w+0x78,2,1,0);
        ((Triple)(base+0x54ee34))(w+0x78,2,3);
        ((Pair)(base+0x65cba0))(w,4);
        ((Triple)(base+0x54533c))(layout,0,1);
        static const unsigned hide[]={17,23,28,35,47,68};
        for(unsigned j=0;j<COUNT(hide);j++) ((Triple)(base+0x54533c))(layout,hide[j],0);
        for(unsigned j=5;j<=10;j++) ((Call)(base+0x56e530))(p,7,j,0);
        ((void(*)(Addr,unsigned,unsigned,float,float))(base+0x570468))(p,1,3,2.2f,1.8f);
        for(unsigned i=0;i<8;i++){
            ((Triple)(base+0x56e538))(p,8+i,0xf4277);
            ((Call)(base+0x56e808))(p,8+i,2,(Addr)(i==0?svc.lang->cook:i==1?svc.lang->eat:""));
            ((Triple)(base+0x54533c))(layout,SLOT(0x163287c+4*i),0);
            ((Triple)(base+0x54533c))(layout,SLOT(0x16328bc+4*i),0);
        }
        ((Call)(base+0x56e808))(p,5,3,(Addr)svc.lang->title);
        painted=true;
    }
    U8(w+0x85)=choice;
    ((Call)(base+0x57033c))(p,58,19,choice);
    for(unsigned i=0;i<2;i++){
        unsigned enabled=i?!U8(svc.kitchen+0x1f):amount(owner,45)>0;
        unsigned color=((unsigned(*)(unsigned,unsigned,unsigned,unsigned))(base+0x550354))(enabled,i==choice,0,0);
        ((Call)(base+0x56e6fc))(p,8+i,2,color);
    }
}
// The village kitchen normally changes music as the order advances. There
// is no village scene transition to restore the previous track in a quest.
static unsigned on_village_music(Addr sound,unsigned cue) {
    if(in_spit_order && (cue==1 || cue==3 || cue==5)) return 0;
    return village_music(sound,cue);
}
static void on_order(Addr w) {
    if(w==svc.window && step==CHOICE){native_panel(w);return;}
    if(w==svc.window && step==ROAST){close_order(w);return;}
    if (w==svc.window && (step==ORDER || step==READY || step==CANCEL)) {
        unsigned state=U8(w+4);
        if(step==CANCEL || step==READY){close_order(w);return;}
        // 12 follows confirmation and funds checks, before the village
        // cutscene. Copy the three values, not pointers to the closing UI.
        if(state==12) {
            if(!valid(word(w+0x128)) || !valid(word(w+0x12c))) {
                step=CANCEL; close_order(w);return;
            }
            dish=U8(word(w+0x128)+U8(w+0x13c));
            sauce=U8(word(w+0x12c)+U8(w+0x13d));pay=U8(w+0x85);
            forge_log(INFO,"[BBQ] dish=%u sauce=%u pay=%u",dish,sauce,pay);
            step=READY;close_order(w);return;
        }
        in_spit_order=true;
        order(w);
        in_spit_order=false;
        return;
    }
    order(w);
}
static void reset_grill(void) { owner=step=buttons=0;painted=false; }
static bool update_grill(void) {
    if(!owner)return false;
    unsigned keys=0;
    for (unsigned i=0;i<16;i++) if((0xf003u>>i&1) && forge_input_isDown(i))keys|=1u<<i;
    unsigned edge=keys&~buttons; buttons=keys;
    Addr h=owner;
    bool live=hunter_in_area(SLOT(SYSTEM),area)==h;
    if (svc.system && (SLOT(SYSTEM)!=svc.system || locale(svc.system)!=svc.lang || SLOT(WINDOWS)!=svc.mgr ||
        SLOT(KITCHEN)!=svc.kitchen || SLOT(VILLAGE)!=svc.village || svc.hunter!=h)) live=false;
    if(step==AUTO || step==LIFT || step==DONE) {
        if (live && (step==AUTO || step==LIFT) && (action(h,71) || (step==LIFT && action(h,72))))return true;
        if (live && step==DONE && !U8(svc.kitchen+0x1f) && linked(h,svc.equip,svc.food) &&
            word(svc.kitchen+TABLES)==svc.data[0] && word(svc.kitchen+TABLES+4)==svc.data[1] &&
            bank_address()==svc.bank && !word(svc.food+4) && !word(svc.food+8) && !word(svc.food+12)) {
            ((Triple)(base+0x1a695c))(svc.kitchen,dish,sauce);
            ((Pair)(base+0x1a6ed0))(svc.kitchen,dish);
            ((Call)(base+0x1a5d5c))(svc.kitchen,dish,sauce,pay);
            apply_meal();
        } else forge_log(INFO,"[BBQ] auto interrupted step=%u",step);
        finish();reset_grill();return true;
    }
    if(!live || !action(h,71)) {
        if(!svc.system){reset_grill();return true;}
        if(step!=CANCEL)forge_log(INFO,"[BBQ] interrupted during menu");
        step=CANCEL;
        if(!svc.window) {finish();reset_grill();return true;}
    }
    if (step==SETUP) {
        painted=false;step=CHOICE;
        begin(area,grill_selected(h));
        if(!svc.system)step=amount(h,45)>0?ROAST:CANCEL;
        return true;
    }
    if(step==CHOICE) {
        if(!svc.system){step=CANCEL;return true;}
        bool meat=amount(h,45)>0,eat=!U8(svc.kitchen+0x1f) && !word(svc.food+4) && !word(svc.food+8) && !word(svc.food+12);
        if(painted && (edge&0xa000) && meat && eat){choice^=1;((Pair)(base+0x54f260))(0,0);}
        if(edge&2 || (!meat && !eat))step=CANCEL;
        else if(painted && (edge&1)){
            if(choice && eat) {
                step=ORDER;
                ((Pair)(base+0x65cbc4))(svc.window,4);
            } else if(!choice && meat){step=ROAST;}
        }
        return false;
    }
    if(step==READY && svc.window && word(svc.mgr+WINDOW)!=svc.window && !U8(svc.kitchen+0x1c)) {
        detach_ui();
        step=AUTO;
        forge_log(INFO,"[BBQ] automatic");
        return true;
    }
    if((step==READY || step==ORDER) && !svc.system) step=CANCEL;
    return !svc.system;
}
static void init_grill(void) {
    static const unsigned sites[][3]={
        {0x28813C,0xE92D4010,0xE1A04001}, {0x2D51B4,0xE92D48F0,0xED2D8B0E},
        {0x2D57AC,0xE92D4010,0xE24DD008}, {0x7313FC,0xE92D4010,0xE1A04000},
        {0x2F8C24,0xEBFE3D44,0xE3500001}, {0x2F9FC4,0xEBFE385C,0xE3500000},
        {0x65CBA0,0xE92D4010,0xE5900034}, {0x65CBC4,0xE92D4010,0xE5900034},
        {0x54EDEC,0xE92D4800,0xE3530001}, {0x54EE34,0xE1C011B4,0xE5D0300E},
        {0x56E808,0xE5900024,0xEAFF6354}, {0x56E6FC,0xE5900024,0xEAFF6241},
        {0x550354,0xE3500000,0xE59F0024}, {0x54F260,0xE3500006,0x812FFF1E},
        {0x950BCC,0xE5D00006,0xE7E00150}, {0x2831E0,0xE92D4800,0xE3A0CC25},
        {0x2B6E94,0xE92D4010,0xE24DD010}, {0x7310B8,0xE92D4800,0xE3A01001},
        {0x570468,0xE2422001,0xE5900024}, {0x57033C,0xE92D4070,0xE1A06000},
        {0x54533C,0xE5903298,0xE1530001}, {0x56E538,0xE59F3014,0xE79F3003},
        {0x56E530,0xE5900024,0xEAFF5C3D}, {0x4EEF00,0xE1A02000,0xE3510004},
        {0x1A695C,0xE92D4BF0,0xE1A05002}, {0x1A6ED0,0xE92D4830,0xE1A04000},
        {0x1A5D5C,0xE92D47F0,0xE24DD010}, {0x4E666C,0xE92D4BF0,0xED2D8B04}
    };
    if(SLOT(0x1838BE0)!=base+BBQ_SOUND)return;
    for(unsigned i=0;i<COUNT(sites);i++){
        const unsigned *a=sites[i];
        if(SLOT(a[0])!=a[1] || SLOT(a[0]+4)!=a[2]){
            forge_log(WARN,"[BBQ] disabled at %x",a[0]);
            return;
        }
    }
    forge_hook_create((void*)(base+0x4e666c),on_village_music,(void**)&village_music);
    if(!village_music)return;
    forge_hook_create((void*)(base+0x7313fc),on_order,(void**)&order);
    forge_hook_create((void*)(base+0x2D57AC),on_raise,(void**)&raise_meat);
    forge_hook_create((void*)(base+0x2D51B4),on_turn,(void**)&turn);
    if(turn)forge_hook_create((void*)(base+0x28813C),count_meat,(void**)&amount);
    grill_hooks=turn && order && raise_meat && amount;
    forge_log(INFO,"[BBQ] native selector enabled=%u",grill_hooks);
}
