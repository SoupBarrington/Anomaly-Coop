#include <cstdio>
#include <cstdlib>
#include <string>
#include <typeinfo>
using std::type_info;
#include <lua.hpp>
#include <luabind/error.hpp>
#include <luabind/luabind.hpp>
#include <luabind/return_reference_to_policy.hpp>
#define XRGAME_EXPORTS
#include "script_capture_write.h"

struct Vector {
    float x=0,y=0,z=0;
    Vector& set(float a,float b,float c) { x=a;y=b;z=c;return *this; }
    Vector& set(const Vector& v) { return set(v.x,v.y,v.z); }
    float magnitude() const { return x*x+y*y+z*z; }
};
struct Owner { Vector position,angle; } owner;
struct Packet { int value=0; };
struct Reader {
    virtual ~Reader()=default;
    int value=0;
    virtual void read(Packet& p) { value=p.value; }
    void write(Packet& p) { p.value=value; }
};
struct WrappedReader : Reader, luabind::wrap_base {
    void read(Packet& p) override { call<void>("read",&p); }
    static void read_static(Reader* self,Packet* p) { self->Reader::read(*p); }
};
Reader reader;
struct Rotation { float yaw=0,pitch=0; };
struct Creature : Reader {
    Rotation torso;
    unsigned char team=0,squad=0,group=0;
    int smart=0;
    float speed=1;
    Rotation* get_torso() { return &torso; }
} creature;
void speed_set(Creature* self,float value) { self->speed=value; }
float speed_get(Creature* self) { return self->speed; }
void clear_smart(Creature* self) { self->smart=65535; }
struct Visual {
    virtual ~Visual()=default;
    std::string name="old";
    const char* get() const { return name.c_str(); }
};
void set_visual(Visual* self,const char* name) { if(name && name[0]) self->name=name; }
struct Inventory {
    virtual ~Inventory()=default;
    std::string upgrade;
    void add(const char* value) { upgrade=value; }
    const char* get() const { return upgrade.c_str(); }
};
struct Mixed : Reader, Visual, Inventory {} mixed;
Vector* position_ref() { return &owner.position; }
Vector* angle_ref() { return &owner.angle; }
bool active=false;
unsigned writes=0;
bool coop_world_capture_writes_active() { return active; }
void coop_world_capture_address_write(const void* address) {
    if(address==&owner || address==&owner.position || address==&owner.angle || address==&reader || address==static_cast<Reader*>(&creature) || address==&creature.torso || address==static_cast<Visual*>(&mixed) || address==static_cast<Inventory*>(&mixed)) ++writes;
}
void basis(const Vector& dir,Vector& up,Vector& right) { up=dir;right=dir; }
void normalized(Vector& dir,Vector& up,Vector& right) { dir.set(1,0,0);basis(dir,up,right); }
int main() {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    using namespace luabind;
    set_allocator(nullptr);
    lua_State* L=luaL_newstate();luaL_openlibs(L);open(L);
    module(L)[class_<Vector>("vector")
        .def(constructor<>())
        .def_readwrite("x",&Vector::x,detail::policy_cons<>(),script_capture_write<Vector>())
        .def_readwrite("y",&Vector::y,detail::policy_cons<>(),script_capture_write<Vector>())
        .def_readwrite("z",&Vector::z,detail::policy_cons<>(),script_capture_write<Vector>())
        .def("set",static_cast<Vector&(Vector::*)(float,float,float)>(&Vector::set),return_reference_to<1>()+script_capture_write<Vector>())
        .def("set",static_cast<Vector&(Vector::*)(const Vector&)>(&Vector::set),return_reference_to<1>()+script_capture_write<Vector>())
        .def("magnitude",&Vector::magnitude),
        class_<Owner>("owner_type")
        .def_readwrite("position",&Owner::position,detail::policy_cons<>(),script_capture_write<Owner>())
        .def_readwrite("angle",&Owner::angle,detail::policy_cons<>(),script_capture_write<Owner>()),
        def("position_ref",&position_ref),def("angle_ref",&angle_ref),
        def("basis",&basis,script_capture_write<Vector,2>()+script_capture_write<Vector,3>()),
        def("normalized",&normalized,script_capture_write<Vector,1>()+script_capture_write<Vector,2>()+script_capture_write<Vector,3>())];
    module(L)[class_<Packet>("packet").def(constructor<>()).def_readwrite("value",&Packet::value),
        class_<Reader,WrappedReader>("reader_type").def(constructor<>())
        .def_readwrite("value",&Reader::value)
        .def("read",&Reader::read,&WrappedReader::read_static,script_capture_write<Reader>())
        .def("write",&Reader::write)];
    get_globals(L)["owner"]=&owner;get_globals(L)["reader"]=&reader;
    module(L)[class_<Rotation>("rotation").def(constructor<>())
        .def_readwrite("yaw",&Rotation::yaw,detail::policy_cons<>(),script_capture_write<Rotation>())
        .def_readwrite("pitch",&Rotation::pitch,detail::policy_cons<>(),script_capture_write<Rotation>()),
        class_<Creature,Reader>("creature_type").def(constructor<>())
        .def_readwrite("team",&Creature::team,detail::policy_cons<>(),script_capture_write<Reader>())
        .def_readwrite("squad",&Creature::squad,detail::policy_cons<>(),script_capture_write<Reader>())
        .def_readwrite("group",&Creature::group,detail::policy_cons<>(),script_capture_write<Reader>())
        .def_readwrite("smart",&Creature::smart,detail::policy_cons<>(),script_capture_write<Reader>())
        .def("o_torso",&Creature::get_torso)
        .def("speed",&speed_get).def("speed",&speed_set,script_capture_write<Reader>())
        .def("clear_smart",&clear_smart,script_capture_write<Reader>())];
    get_globals(L)["creature"]=&creature;
    module(L)[class_<Visual>("visual_type")
        .def("visual_name",&Visual::get).def("set_visual_name",&set_visual,script_capture_write<Visual>()),
        class_<Inventory>("inventory_type")
        .def("upgrade_name",&Inventory::get).def("add_upgrade",&Inventory::add,script_capture_write<Inventory>()),
        class_<Mixed,bases<Reader,Visual,Inventory>>("mixed_type").def(constructor<>())];
    get_globals(L)["mixed"]=&mixed;
    get_globals(L)["visual_part"]=static_cast<Visual*>(&mixed);
    get_globals(L)["inventory_part"]=static_cast<Inventory*>(&mixed);
    auto run=[&](const char* code,unsigned expected) {
        writes=0;
        if(luaL_dostring(L,code)) { std::puts(lua_tostring(L,-1));std::exit(1); }
        if(writes!=expected) { std::printf("writes=%u expected=%u: %s\n",writes,expected,code);std::exit(2); }
    };
    run("saved=position_ref(); saved:set(1,2,3)",0); // reference obtained before capture
    active=true;
    run("assert(saved.x==1); assert(saved:magnitude()==14)",0);
    run("saved.x=9; saved.x=1; assert(owner.position.x==1)",2);
    run("saved.y=7; saved.z=8; assert(owner.position.y==7 and owner.position.z==8)",2);
    run("assert(saved:set(3,4,5)==saved); saved:set(1,7,8)",2);
    run("saved:set(vector():set(2,3,4)); assert(owner.position.x==2)",1);
    run("owner.position=vector():set(8,9,10); assert(saved.x==8)",1);
    run("owner.angle=vector():set(1,2,3); angle_ref().x=4",2);
    run("local copy=owner.position; copy.x=99; assert(owner.position.x==8)",0);
    run("local tmp=vector():set(1,2,3); tmp.x=4; tmp:set(saved)",0);
    run("basis(saved,vector(),vector())",0); // read-only first argument
    run("basis(vector(),saved,angle_ref())",2);
    run("normalized(saved,angle_ref(),vector())",2);
    active=false;run("saved.x=17; saved:set(1,2,3); owner.position=vector()",0);
    run("p=packet(); p.value=3; reader:read(p); assert(reader.value==3)",0);
    active=true;
    run("p.value=7; reader:read(p); p.value=3; reader:read(p); assert(reader.value==3)",2);
    run("reader_type.read(reader,p)",1);
    run("reader:write(p); assert(p.value==3)",0);
    run("local other=reader_type(); other:read(p); assert(other.value==3)",0);
    active=false;run("reader:read(p)",0);
    run("torso=creature:o_torso(); torso.yaw=1; creature.team=2",0);
    active=true;
    run("assert(torso.yaw==1 and creature.team==2 and creature:speed()==1)",0);
    run("torso.yaw=5; torso.yaw=1; assert(creature:o_torso().yaw==1)",2);
    run("torso.pitch=2; torso.pitch=0",2);
    run("creature.team=3; creature.team=2; creature.squad=1; creature.group=4",4);
    run("creature.smart=3; creature:clear_smart(); assert(creature.smart==65535)",2);
    run("creature:speed(5); creature:speed(1); assert(creature:speed()==1)",2);
    run("local other=creature_type(); other.team=1; other:o_torso().pitch=3; other:speed(2)",0);
    run("local r=rotation(); r.yaw=1; r.pitch=2",0);
    active=false;run("creature.team=0; torso.yaw=0; creature:speed(2)",0);
    if(static_cast<void*>(static_cast<Visual*>(&mixed))==static_cast<void*>(&mixed) ||
       static_cast<void*>(static_cast<Inventory*>(&mixed))==static_cast<void*>(&mixed)) return 3;
    run("mixed:set_visual_name('old'); mixed:add_upgrade('a')",0);
    active=true;
    run("assert(mixed:visual_name()=='old' and mixed:upgrade_name()=='a')",0);
    run("mixed:set_visual_name('new'); mixed:set_visual_name('old'); assert(mixed:visual_name()=='old')",2);
    run("mixed:add_upgrade('b'); assert(mixed:upgrade_name()=='b')",1);
    run("mixed:add_upgrade('b')",1); // conservative same-value call
    run("mixed:set_visual_name(''); assert(mixed:visual_name()=='old')",1); // successful wrapper return
    run("local other=mixed_type(); other:set_visual_name('new'); other:add_upgrade('a')",0);
    run("visual_part:set_visual_name('old'); inventory_part:add_upgrade('c')",2);
    active=false;run("mixed:set_visual_name('final'); mixed:add_upgrade('d')",0);
    lua_close(L);
    std::puts("PASS real Lua/luabind policies: 14 vector + 6 packet + 10 creature + 9 mixin scenarios");
}

