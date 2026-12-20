"""Run the packaged ARM NRO with synthetic Forge imports and game objects."""
from pathlib import Path
import struct
import re
import unicorn as uc
from unicorn import arm_const as arm

image = Path("out/grill-x-eat/romfs/nativeNX/plugins/grill_x_eat.nro").read_bytes()
assert image[16:20] == b"NRO0" and len(image) == struct.unpack_from("<I", image, 24)[0]
BASE, HOST, GAME = 0x4000000, 0x10000, 0x704000
SYSTEM, PLAYERS, HUNTER = 0x3000000, 0x3001000, 0x3002000
cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_ARM)
cpu.mem_map(BASE, len(image))
cpu.mem_map(HOST, 0x10000)
cpu.mem_map(GAME, 0x1900000, uc.UC_PROT_READ)
cpu.mem_map(SYSTEM, 0x4000, uc.UC_PROT_READ)
cpu.mem_write(BASE, image)
cpu.reg_write(arm.UC_ARM_REG_FPEXC, 1 << 30)
cpu.reg_write(arm.UC_ARM_REG_C1_C0_2, 0xF00000)

def read32(i):
    return struct.unpack_from("<I", image, i)[0]

def write(p, value):
    cpu.mem_write(p, struct.pack("<I", value))

def string(addr):
    return bytes(cpu.mem_read(addr, 128)).split(b"\0")[0].decode()

mod = read32(4)
assert image[mod:mod+4] == b"MOD0"
dyn = mod + read32(mod+4)
tags = {}
while read32(dyn):
    tags[read32(dyn)] = read32(dyn+4)
    dyn += 8
names, exports = [], {}
for i in range(tags[6], tags[6]+read32(0x7c), 16):
    name = string(BASE + tags[5] + read32(i))
    names.append(name)
    if read32(i+4):
        exports[name] = BASE + read32(i+4)
imports = {}
for start, size in ((17, 18), (23, 2)):
    if start not in tags:
        continue
    for i in range(tags[start], tags[start]+tags[size], 8):
        dst, info = struct.unpack_from("<II", image, i)
        if info == 23:  # R_ARM_RELATIVE
            write(BASE+dst, BASE+read32(dst))
        else:
            assert info & 255 == 22  # R_ARM_JUMP_SLOT
            stub = HOST + len(imports)*4
            imports[stub] = names[info >> 8]
            write(stub, 0xE12FFF1E)  # bx lr
            write(BASE+dst, stub)
assert set(imports.values()) == {"forge_mem_getMainTextAddr", "forge_hook_create", "forge_log", "forge_input_isDown",
                                 "forge_singleton_getInstanceByName"}

hooks = {}
events, meals = [], []
singletons = {}
def stub_call(cpu, pc, size, data):
    fn = imports[pc]
    if fn == "forge_log":
        fmt = string(cpu.reg_read(arm.UC_ARM_REG_R1))
        if " MEAL " in fmt:
            args = (cpu.reg_read(arm.UC_ARM_REG_R2), cpu.reg_read(arm.UC_ARM_REG_R3))
            args += struct.unpack("<7I", cpu.mem_read(cpu.reg_read(arm.UC_ARM_REG_SP), 28))
            meals.append(fmt % args)
        else:
            events.append(string(cpu.reg_read(arm.UC_ARM_REG_R2)) if "%s" in fmt else fmt)
    elif fn == "forge_hook_create":
        target = cpu.reg_read(arm.UC_ARM_REG_R1)
        hooks[target-GAME] = cpu.reg_read(arm.UC_ARM_REG_R2)
        write(cpu.reg_read(arm.UC_ARM_REG_R3), target)
    elif fn == "forge_input_isDown":
        cpu.reg_write(arm.UC_ARM_REG_R0, int(cpu.reg_read(arm.UC_ARM_REG_R0) in buttons))
    elif fn == "forge_mem_getMainTextAddr":
        cpu.reg_write(arm.UC_ARM_REG_R0, GAME)
    else:
        name = string(cpu.reg_read(arm.UC_ARM_REG_R0))
        cpu.reg_write(arm.UC_ARM_REG_R0, singletons.get(name, 0))

buttons = set()
cpu.hook_add(uc.UC_HOOK_CODE, stub_call, begin=HOST, end=HOST+4*len(imports)-1)
def call(name, arg=0):
    cpu.reg_write(arm.UC_ARM_REG_SP, HOST+0xF000)
    cpu.reg_write(arm.UC_ARM_REG_LR, HOST+0x100)
    cpu.reg_write(arm.UC_ARM_REG_R0, arg)
    cpu.emu_start(exports["forge_"+name], HOST+0x100, count=10000)
    assert cpu.reg_read(arm.UC_ARM_REG_PC) == HOST+0x100

def frames(n=24):
    for _ in range(n):
        call("onUpdate")

call("onLoad", HOST+0x200)
assert cpu.mem_read(HOST+0x200, 6) == struct.pack("<3H", 2, 0, 0)
assert string(HOST+0x206) == "grill-x-eat 1.2.1"
call("onInit")
frames()
assert len(events) == 1 and "disabled" in events[0]
for offset, value in {
    0x3F8634:0xE590001C, 0x3F8638:0xE2400005, 0x3F864C:0xE3A0100B,
    0x3F8398:0xE5900030, 0x3F839C:0xE12FFF1E, 0x276278:0xE92D4010,
    0x27627C:0xE1A04000, 0x276294:0xE590001C,
    0x1838BB4:GAME+0x188CA48, 0x1838D80:GAME+0x1885B58,
}.items():
    write(GAME+offset, value)
call("onInit")
assert "meal probe disabled" in events[-2]
assert "ready" in events[-1]
events.clear()
frames()
write(GAME+0x188CA48, SYSTEM)
write(SYSTEM+0x1C, 7)
frames()
write(SYSTEM+0x1C, 5)
write(GAME+0x1885B58, PLAYERS)
write(SYSTEM+0x30, 4)
frames()
write(SYSTEM+0x30, 2)
write(PLAYERS+0x1C+8, HUNTER)
write(HUNTER+0x13D8, 100)
cpu.mem_write(HUNTER+0x13E4, struct.pack("<f", 600))
frames(48)
write(HUNTER+0x1054, 1)
frames(12)  # transient change must not be reported
write(HUNTER+0x1054, 0)
frames()
write(HUNTER+0x1054, 1)
frames()
write(HUNTER+0x1054, 8)
frames()
write(HUNTER+0x1054, 0xff)
frames()
write(SYSTEM+0x1C, 2)
frames()
assert events == ["UNKNOWN", "OUTSIDE", "LOADING", "CAMP", "FIELD", "FIELD", "LOADING", "OUTSIDE"], events
assert not meals
print("ARM32 NRO OK: version, imports, signatures, read-only data, debounce and", events)
for offset, value in {
    0x18391C4:GAME+0x1858978, 0x1838BC4:GAME+0x1896C20,
    0x1A5D5C:0xE92D47F0, 0x1A5D78:0xE5CA001F, 0x1A5D7C:0xE5CA5021,
    0x1A5DAC:0xE5C70004, 0x1A5DF8:0xE5C74005, 0x4D31AC:0xE280001C, 0x4D31B0:0xE12FFF1E,
    0x1A52E8:0xE58401E4, 0x1A53CC:0xE5840200,
}.items():
    write(GAME+offset, value)
kitchen, skill = SYSTEM+0x300, SYSTEM+0x600
singletons.update(sKitchen=kitchen, sSkill=skill)
call("onInit")
frames()
assert not meals  # a stale singleton must not be read
write(GAME+0x1858978, kitchen)
write(GAME+0x1896C20, skill)
write(kitchen+0x20, 0xff00)
for i in range(8):
    write(kitchen+0x1e4+4*i, SYSTEM)
frames()
write(kitchen+0x1c, 1)
frames()
write(kitchen+0x1c, 1<<24)
write(kitchen+0x20, 0)
write(skill+0x20, 10 | (25<<8))
write(skill+0x28, 59<<8)
frames()
for i in range(8):
    write(kitchen+0x1e4+4*i, 0)
frames()
assert len(meals) == 4 and "menu=1 eaten=0 dish=255" in meals[1], meals
assert "tables=0xff menu=0 eaten=1 dish=0 hpBonus=10 staminaBonus=25 skills=59,0,0" in meals[2]
assert "tables=0x0 menu=0 eaten=1" in meals[3]
print("Meal transitions OK", meals[-1])

# A second scenario emulates the native window, its resources and stat calculator.
# All other game code stays non-executable.
def get(addr):
    return struct.unpack("<I", cpu.mem_read(addr, 4))[0]

def byte(addr):
    return cpu.mem_read(addr, 1)[0]

def put_float(addr, value):
    cpu.mem_write(addr, struct.pack("<f", value))

def read_float(addr):
    return struct.unpack("<f", cpu.mem_read(addr, 4))[0]

def half(addr):
    return struct.unpack("<H", cpu.mem_read(addr, 2))[0]

def put_half(addr, value):
    cpu.mem_write(addr, struct.pack("<H", value))

cpu.mem_protect(SYSTEM, 0x4000, uc.UC_PROT_READ | uc.UC_PROT_WRITE)
cpu.mem_map(SYSTEM+0x4000, 0x10000)
cpu.mem_map(GAME+0x2126000, 0x1000, uc.UC_PROT_READ)
eq, mgr, hud, menu, panel, bank, msg, res, table, win = [
    SYSTEM+i*0x1000 for i in range(4,14)
]
singletons["sMessage"] = msg
village = SYSTEM+0xE000
write(GAME+0x1838FC0, GAME+0x18979F0)
write(GAME+0x18979F0, village)
write(village+0x1E0, 1)
write(village+0x1E4, 32)
write(SYSTEM+0x1C, 5)
write(SYSTEM+0x30, 0)
write(SYSTEM+0xA4, 3<<8)
write(PLAYERS+0x1C+8, 0)
write(PLAYERS+0x1C, HUNTER)
write(HUNTER+0x1054, 0)
write(HUNTER+0x13C4, eq)
write(HUNTER+0x13CC, 1)
write(eq+0x504, 4)
write(eq+0x50C, HUNTER)
write(eq+0x510, skill+0x1C)
write(kitchen+0x1C, 0)
write(skill+0x20, 0)
write(skill+0x28, 0)
write(GAME+0x1899458, mgr)
write(GAME+0x2126A64, res)
write(mgr+0x150, hud)
write(mgr+0x154, menu)
write(menu+0x38, 1)
write(hud+0x30, 1)
write(hud+0x34, hud+0x60)
write(hud+0x60, panel)
write(panel+0x18, 1)
write(msg+0x5C, msg+0x80)
write(msg+0x84, msg+0x90)
write(msg+0x90, bank)
write(msg+0x94, 42)
write(res, res+0x80)
write(res+0xB0, GAME+0x3DEF38)
put_half(HUNTER+0x13D6, 69)
put_half(HUNTER+0x13DA, 83)
put_half(HUNTER+0x13DE, 100)
put_float(HUNTER+0x13E0, 411.5)
signatures = {
    0x50ADFC:(0xE5D02384, 0xE3520000), 0x50AE08:(0x158021E0, 0x158011E4),
    0x1A5A4C:(0xE3A01001, 0xEB0D94E9),
    0x3DEF38:(0xEA1FAF76, 0xEA0F4120), 0xBCAD18:(0xE92D4FF0, 0xE24DD054),
    0x55E4F8:(0xE92D4830, 0xE24DD010), 0x730C2C:(0xE92D4830, 0xE1A02001),
    0x887660:(0xE1A01000, 0xE59F0010), 0xB84140:(0xE59F0004, 0xE79F0000),
    0x56DF00:(0xE92D4070, 0xE24DD018), 0x56E04C:(0xE92D4070, 0xE24DD018),
    0x65D464:(0xE92D4830, 0xE59F008C), 0x26FC24:(0xE92D48F0, 0xE24DD008),
    0x2864D4:(0xE30123C4, 0xE7900002), 0xE1DBC:(0xE3550000, 0x11D500D4),
    0xE1E7C:(0xE3520000, 0x0A000007), 0x2A43D4:(0xE30153D8, 0xE1A07004),
}
calls, resources = [], set()
fail_at = 0

def native(cpu, pc, size, data):
    fn = pc-GAME
    calls.append(fn)
    arg = cpu.reg_read(arm.UC_ARM_REG_R0)
    result = 0
    if fn == 0x3DEF38:
        paths.append(string(cpu.reg_read(arm.UC_ARM_REG_R2)))
        assert arg == res and cpu.reg_read(arm.UC_ARM_REG_R3) == 1
        if len(resources)+1 != fail_at:
            result = table+len(resources)*0x100
            write(result+0x88, 1)
            write(result+0x64, 99)
            resources.add(result)
    elif fn == 0x28813C:
        result = raw_meat
    elif fn == 0x56E808:
        labels.append(string(cpu.reg_read(arm.UC_ARM_REG_R3)))
    elif fn == 0x7310B8:
        write(mgr+0x15C, 0)
    elif fn == 0x7313FC:
        # The original kitchen update tail-calls the village music function.
        cpu.reg_write(arm.UC_ARM_REG_R0, sound)
        cpu.reg_write(arm.UC_ARM_REG_R1, cue)
        cpu.reg_write(arm.UC_ARM_REG_PC, hooks[0x4E666C])
        return
    elif fn == 0x4E666C:
        assert arg == sound
        music.append(cpu.reg_read(arm.UC_ARM_REG_R1))
        result = 1
    elif fn == 0x950BCC:
        result = 1
    elif fn == 0x4EEF00:
        # The native turn action starts and resolves the song on this same object.
        assert arg == sound, f"BBQ result sent to {arg:#x}, expected {sound:#x}"
        assert cpu.reg_read(arm.UC_ARM_REG_R1) == 0x82
        assert cpu.reg_read(arm.UC_ARM_REG_R2) == 0
    elif fn == 0x1A5D5C:
        assert arg == kitchen and cpu.reg_read(arm.UC_ARM_REG_R1)==3
        write(kitchen+0x1C,1<<24)
        write(skill+0x20,10)
    elif fn in (0x65CBC4,0x54EDEC,0x54EE34,0x65CBA0,0x54533C,0x56E530,0x570468,0x56E538,
                0x57033C,0x550354,0x56E6FC,0x54F260,0x1A695C,0x1A6ED0,0x2D57AC,0x2D51B4,
                0x2831E0,0x2B6E94):
        pass
    elif fn == 0xB84140:
        result = res
    elif fn == 0x887660:
        resources.remove(arg)
    elif fn == 0x55E4F8:
        assert arg == mgr and cpu.reg_read(arm.UC_ARM_REG_R1) == 6
        assert get(cpu.reg_read(arm.UC_ARM_REG_SP)) == 6
        assert len(resources) == 14
        write(village+0x1E0, 2)
        write(village+0x1E4, 22)
        write(mgr+0x15C, win)
    elif fn in (0x56E04C, 0x56DF00):
        assert arg == panel
        write(panel+0x18, int(fn == 0x56DF00))
    elif fn == 0x26FC24:
        assert arg == eq
        write(eq+0x338, 110 | 750<<16)
    elif fn == 0x2864D4:
        assert arg == HUNTER and cpu.reg_read(arm.UC_ARM_REG_R1) == 59
        result = 1
    else:
        assert fn == 0x65D464
    cpu.reg_write(arm.UC_ARM_REG_R0, result)
    cpu.reg_write(arm.UC_ARM_REG_PC, cpu.reg_read(arm.UC_ARM_REG_LR))
for fn, pair in signatures.items():
    write(GAME+fn, pair[0])
    write(GAME+fn+4, pair[1])
    cpu.mem_protect((GAME+fn)&~4095, 4096, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
cpu.hook_add(uc.UC_HOOK_CODE, native, begin=GAME, end=GAME+0x1400000)
call("onInit")
frames()

def clean(phase=1):
    assert (get(village+0x1E0), get(village+0x1E4)) == (phase,32)
    assert not resources and not get(mgr+0x15C)
    assert not byte(SYSTEM+0xA0) and not byte(mgr+0x1A2) and byte(panel+0x18)
    assert not any(cpu.mem_read(bank, 42*4))
    assert not any(cpu.mem_read(kitchen+0x1E4, 8*4))

# Spit selection is read-only. The old camp shortcuts must never open a menu.
pouch=SYSTEM+0x12000
write(GAME+0x183A828,GAME+0x18584B8)
write(GAME+0x18584B8,pouch)
write(GAME+0x19C070,0xE0880105)
write(GAME+0x19C074,0xE1D011FC)
write(GAME+0x19C080,0xE1D011BA)
write(HUNTER+0x1054,1)
write(kitchen+0x1C,0)
write(skill+0x20,0)
write(skill+0x28,0)
buttons.clear()
frames(48)
slot=HUNTER+0x3298
def select_item(index,item,count):
    put_half(slot,index)
    put_half(pouch+0x1A+4*index,item)
    put_half(pouch+0x1C+4*index,count)

write(village+0x1E0,7)
select_item(3,44,1)
paths=[]
# Enable the native selector in a separate run. Mirror its signature table
# in the synthetic game and invoke the actual callbacks registered by the NRO.
assert not hooks
source = Path("src/grill.inc").read_text()
sites = re.findall(r"\{(0x\w+),(0x\w+),(0x\w+)\}", source)
for offset, first, second in sites:
    addr = GAME + int(offset, 16)
    write(addr, int(first, 16))
    write(addr+4, int(second, 16))
    cpu.mem_protect(addr & ~4095, 4096, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
sound = SYSTEM+0x13000
write(GAME+0x1838BE0, GAME+0x1896F5C)
write(GAME+0x1896F5C, sound)
buttons.clear()
call("onInit")
assert set(hooks) == {0x28813C, 0x2D51B4, 0x2D57AC, 0x7313FC, 0x4E666C}

def callback(fn, arg=HUNTER, ret=HOST+0x100):
    cpu.reg_write(arm.UC_ARM_REG_SP, HOST+0xF000)
    cpu.reg_write(arm.UC_ARM_REG_LR, ret)
    cpu.reg_write(arm.UC_ARM_REG_R0, arg)
    cpu.reg_write(arm.UC_ARM_REG_R1, 45)
    cpu.emu_start(hooks[fn], ret, count=10000)
    assert cpu.reg_read(arm.UC_ARM_REG_PC) == ret
    return cpu.reg_read(arm.UC_ARM_REG_R0)

def tap(key):
    buttons.add(key)
    frames(1)
    buttons.clear()
    frames(1)

labels = []
music = []
write(win, win+0x200)
write(win+0x240, GAME+0x7310B8)
write(win+0x34, win+0x300)
write(win+0x310, win+0x400)
write(win+0x400, GAME+0x1771064)
write(win+0x424, win+0x500)
write(win+0x128, win+0x600)
write(win+0x12C, win+0x604)
write(win+0x600, 3)
write(win+0x604, 53)
act = HUNTER+0x250A
put_half(HUNTER+0x2506, 1)

def selector():
    paths.clear()
    labels.clear()
    write(HUNTER+4, 0)
    put_half(act, 71)
    write(win+4, 0)
    callback(0x2D51B4)
    frames(4)
    assert get(mgr+0x15C) == win, events[-5:]
    callback(0x7313FC, win)
    english = byte(SYSTEM+0xA5)==1
    assert labels[:2] == (["Cook Meat","Eat"] if english else ["Asar carne","Comer"])
    assert labels[-1] == ("BBQ Spit" if english else "Asador")
    code = "eng" if english else "spa"
    assert len(paths)==14 and all(p.startswith(code+chr(92)) and p.endswith("_"+code) for p in paths[:6])
    assert byte(win+0x85) == int(not raw_meat)

def order_meal():
    global cue
    selector()
    if raw_meat:
        tap(15)
        callback(0x7313FC, win)
    assert byte(win+0x85) == 1
    tap(0)
    music.clear()
    for cue in (3, 1, 5, 10):
        callback(0x7313FC, win)
    assert music == [10]  # Only kitchen track changes are suppressed.
    cue = 1
    callback(0x7313FC, win+0x800)
    assert music == [10, 1]  # Other windows still reach the original.
    write(win+4, 12)
    callback(0x7313FC, win)
    frames(2)
    assert not get(mgr+0x15C) and resources

for area in (0,1):
    write(HUNTER+0x1054,area)
    write(SYSTEM+0x48,1)
    write(GAME+0x6C0380,0xE5C50048)
    put_float(HUNTER+0x40,880)
    put_float(HUNTER+0x48,1160)
    frames(60)
    for keys in ([0],[6,7]):
        buttons.update(keys)
        frames(100)
        buttons.clear()
        frames(30)
        clean(7)
        assert not calls

raw_meat = 0
write(SYSTEM+0xA4, 2<<8)
assert callback(0x28813C, ret=GAME+0x2F8C28) == 0
write(SYSTEM+0xA4, 1<<8)
for index,item,count in [(0,45,1),(1,44,0),(39,1719,65535),(40,44,1),(49,44,1)]:
    select_item(index,item,count)
    assert callback(0x28813C, ret=GAME+0x2F8C28) == 0
select_item(3,44,1)
for fail_at in range(1,15):
    put_half(act,71)
    callback(0x2D51B4)
    frames(2)
    put_half(act,0)
    frames(2)
    clean(7)
    assert 0x55E4F8 not in calls
fail_at=0
print("Camp and field shortcuts removed, language guards, item checks and partial load cleanup OK")
# Do not finish opening the selector on a changed character or language.
for address,changed,previous in [(SYSTEM+0x30,1,0),(PLAYERS+0x1C,0,HUNTER),
                                (SYSTEM+0xA4,3<<8,1<<8),(village+0x1E0,8,7),
                                (HUNTER+0x1054,2,1),(slot,40,3)]:
    put_half(act,71)
    callback(0x2D51B4)
    frames(1)
    assert len(resources)==14
    write(address,changed)
    frames(5)
    write(address,previous)
    put_half(act,0)
    frames(2)
    clean(7)
    assert 0x55E4F8 not in calls
print("Changed player, area, selection, language and departure during loading OK")
cpu.mem_protect(pouch,4096,uc.UC_PROT_READ)
for language, item in ((1,44),(1,1719),(3,44),(3,1719)):
    write(SYSTEM+0xA4,language<<8)
    select_item(3, item, 1)
    write(kitchen+0x1C, 0)
    write(skill+0x20, 0)
    put_half(HUNTER+0x13D8, 100)
    put_half(HUNTER+0x13D6, 90)
    frames(48)
    raw_meat = 0
    before = calls.count(0x1A5D5C)
    results = calls.count(0x4EEF00)
    selector()
    tap(1)
    callback(0x7313FC, win)
    frames(3)
    put_half(act,0)
    frames(2)
    clean(7)
    for site in (0x2F8C28, 0x2F9FC8):
        assert callback(0x28813C, ret=GAME+site) == 1
    assert callback(0x28813C) == 0
    selector()
    put_half(act, 40)  # Hit with selector open
    frames(1)
    callback(0x7313FC, win)
    frames(3)
    clean(7)
    order_meal()
    put_half(act, 40)  # Hit after confirmation
    frames(3)
    clean(7)
    assert calls.count(0x1A5D5C) == before
    assert not byte(kitchen+0x1F)
    assert calls.count(0x4EEF00) == results
    order_meal()
    write(HUNTER+0x32D8, 2)
    callback(0x2D51B4)
    assert calls[-2:] == [0x4EEF00, 0x2831E0]
    put_half(act, 72)
    frames(2)
    assert calls.count(0x1A5D5C) == before
    write(HUNTER+4, 1<<8)
    callback(0x2D57AC)
    frames(24)
    clean(7)
    assert calls.count(0x1A5D5C) == before+1
    assert half(HUNTER+0x13D8) == 110
    assert callback(0x28813C, ret=GAME+0x2F8C28) == 0
    raw_meat = 1
    selector()
    tap(15)
    callback(0x7313FC, win)
    assert byte(win+0x85) == 0
    tap(0)
    callback(0x7313FC, win)
    frames(2)
    callback(0x2D51B4)
    assert calls[-1] == 0x2D51B4
    assert calls.count(0x4EEF00) == results+1
    put_half(act, 0)
    frames(2)
    clean(7)
    assert calls.count(0x1A5D5C) == before+1
print("Native BBQ OK: both spits, item checks, hit, retry, perfect lift, single payment and manual roast")
music.clear()
for cue in (1, 3, 5):
    callback(0x7313FC, win)
assert music == [1, 3, 5]
print("Audio OK: kitchen cues scoped to spit orders, normal village music and native BBQ result")
