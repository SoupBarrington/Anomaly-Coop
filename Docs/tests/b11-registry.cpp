#include "coop_world_registry.h"
#include <cstdio>
#include <stdexcept>
#include <algorithm>
using namespace coop_world;
static void check(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
#include "b11-context.h"
#include "b11-domains.h"
#include "b11-life.h"
#include "b11-snapshot.h"
#include "b11-mirror-audit.h"
int main()
{
    try {
        const Scope scope{123,1,1};
        ObjectKey a{scope,100,1}, b{scope,101,1};
        Registry r(3); uint16_t local=999;
        check(!r.begin({}) && r.begin(scope),"invalid scope/begin");
        check(r.bind(a,10)==BindResult::Bound,"bind");
        check(r.resolve(a,local) && local==10,"resolve");
        ObjectKey back;check(r.reverse(10,back) && back.id==100 && back.incarnation==1,"reverse");
        check(r.bind(a,10)==BindResult::Duplicate && r.live_count()==1,"duplicate created object");
        check(r.bind(a,11)==BindResult::LiveConflict && r.bind(b,10)==BindResult::LocalConflict,"alias accepted");
        check(r.bind(b,65535)==BindResult::Invalid,"sentinel accepted");
        Registry zero;check(zero.begin(scope) && zero.bind(a,0)==BindResult::Bound,"valid engine id zero rejected");
        check(zero.resolve(a,local) && local==0 && zero.reverse(0,back) && back.id==a.id,"zero mapping");
        check(zero.bind(b,1,&a)==BindResult::Bound && zero.erase(a,local)==EraseResult::HasChildren,"zero parent lost");
        check(zero.erase(b,local)==EraseResult::Removed && zero.erase(a,local)==EraseResult::Removed && local==0 && zero.end(),"zero teardown");
        puts("PASS exact identity and collision handling");

        check(r.bind(b,11,&a)==BindResult::Bound,"child bind");
        check(r.erase(a,local)==EraseResult::HasChildren && r.resolve(a,local),"parent destroyed before child");
        check(r.erase(b,local)==EraseResult::Removed && local==11,"child removal");
        check(r.erase(a,local)==EraseResult::Removed && local==10,"parent removal");
        local=999;check(r.erase(a,local)==EraseResult::Duplicate && local==999,"duplicate mutated destroy target");
        check(r.bind(a,10)==BindResult::Stale,"tombstone resurrected");
        puts("PASS parent lifecycle and duplicate destroy");

        ObjectKey next=a;next.incarnation=2;
        check(r.bind(next,10)==BindResult::Bound,"new incarnation");
        local=999;check(r.erase(a,local)==EraseResult::Stale && local==999,"stale event found new target");
        check(!r.resolve(a,local) && r.resolve(next,local) && local==10,"old id resolves new life");
        check(r.bind(b,12,&a)==BindResult::Invalid,"stale parent accepted");
        check(r.erase(next,local)==EraseResult::Removed,"new life removal");
        ObjectKey newer=b;newer.incarnation=2;
        check(r.bind(newer,10)==BindResult::Bound,"local id reuse");
        check(r.erase(next,local)==EraseResult::Duplicate && r.resolve(newer,local),"old life removed reused local id");
        puts("PASS stale generation and local id reuse isolation");

        auto wrong=newer;wrong.scope.authority_epoch=2;
        check(r.bind(wrong,12)==BindResult::WrongScope && r.erase(wrong,local)==EraseResult::WrongScope,"authority epoch not checked");
        wrong=newer;wrong.scope.map=2;check(!r.resolve(wrong,local),"other map resolved");
        wrong=newer;wrong.scope.session=124;check(!r.resolve(wrong,local),"other session resolved");
        check(!r.begin({124,1,1}) && !r.end(),"live registry reset");
        check(r.erase(newer,local)==EraseResult::Removed && r.end() && r.begin({124,1,1}),"drained scope could not end");
        check(!r.resolve(newer,local) && r.history_count()==0,"old session binding survived");
        puts("PASS scope isolation and explicit teardown");

        Registry bounded(1);check(bounded.begin(scope),"bounded begin");
        check(bounded.bind(a,1)==BindResult::Bound && bounded.erase(a,local)==EraseResult::Removed,"bounded lifecycle");
        check(bounded.bind(b,2)==BindResult::Full && bounded.history_count()==1,"unbounded tombstones");
        check(bounded.bind(next,2)==BindResult::Bound,"same object new life consumes history");
        ObjectKey absent{scope,999,1};local=999;
        check(bounded.erase(absent,local)==EraseResult::Unknown && local==999,"unknown destroy mutation");
        puts("PASS bounded history and unknown object rejection");
        Registry ownership;check(ownership.begin(scope),"ownership begin");
        ObjectKey container{scope,200,1}, item{scope,201,1}, nested{scope,202,1};
        check(ownership.bind(container,20)==BindResult::Bound &&
            ownership.bind(item,21)==BindResult::Bound &&
            ownership.bind(nested,22,&item)==BindResult::Bound,"ownership fixture");
        check(ownership.reparent(item,1,&container)==ParentResult::Changed,"pickup");
        check(ownership.reparent(item,1,&container)==ParentResult::Duplicate,"duplicate pickup");
        check(ownership.reparent(item,1)==ParentResult::Conflict,"conflicting repeated result");
        check(ownership.reparent(item,3)==ParentResult::Gap,"missing ownership event accepted");
        ObjectKey parent;uint64_t revision=999;
        check(ownership.parent_of(item,parent,revision) && parent.id==container.id && revision==1,"failed update mutated parent");
        check(ownership.reparent(container,1,&nested)==ParentResult::Cycle,"indirect cycle accepted");
        check(ownership.reparent(item,2,&item)==ParentResult::Cycle,"self cycle accepted");
        check(ownership.reparent(item,2)==ParentResult::Changed,"drop");
        check(ownership.reparent(item,1,&container)==ParentResult::Stale,"late pickup reversed drop");
        check(ownership.parent_of(item,parent,revision) && !parent.valid() && revision==2,"drop parent");
        check(ownership.reparent(item,3,&container)==ParentResult::Changed,"second pickup");
        check(ownership.reparent(item,1,&container)==ParentResult::Stale,"ABA old pickup accepted");
        puts("PASS ordered ownership, duplicates, conflicts, gaps and cycles");

        wrong=item;wrong.scope.session++;
        check(ownership.reparent(wrong,4)==ParentResult::WrongScope,"ownership session isolation");
        wrong=item;wrong.incarnation++;
        check(ownership.reparent(wrong,4)==ParentResult::Stale,"ownership life isolation");
        check(ownership.reparent(absent,1)==ParentResult::Unknown,"unknown ownership target");
        check(ownership.reparent(item,0)==ParentResult::Invalid,"zero revision");
        wrong=container;wrong.incarnation++;
        check(ownership.reparent(item,4,&wrong)==ParentResult::Invalid,"stale owner accepted");
        check(ownership.parent_of(item,parent,revision) && revision==3 && parent.id==container.id,"rejected updates changed owner");
        puts("PASS rejected ownership leaves original binding intact");

        unsigned removed=0;ObjectKey leaf;
        while(ownership.next_leaf(leaf,local)) {
            check(ownership.erase(leaf,local)==EraseResult::Removed,"teardown selected a parent");
            check(++removed<=3,"teardown does not terminate");
        }
        check(removed==3 && ownership.end(),"teardown incomplete");
        check(!ownership.next_leaf(leaf,local),"empty teardown returned binding");
        check(ownership.begin(scope),"restart after teardown");
        check(ownership.bind(item,21)==BindResult::Bound && ownership.parent_of(item,parent,revision) && revision==0,"revision survives end");
        puts("PASS child-first teardown and clean restart");
        Registry deep;check(deep.begin(scope),"deep begin");
        ObjectKey previous{};
        for (uint32_t id=1;id<=20000;++id) {
            ObjectKey current{scope,id,1};
            check(deep.bind(current,static_cast<uint16_t>(id),id==1?nullptr:&previous)==BindResult::Bound,"deep bind");
            previous=current;
        }
        ObjectKey root{scope,1,1};
        check(deep.reparent(root,1,&previous)==ParentResult::Cycle,"deep cycle accepted");
        for (uint32_t id=20000;id>0;--id) {
            check(deep.next_leaf(leaf,local) && leaf.id==id,"deep leaf order");
            check(deep.erase(leaf,local)==EraseResult::Removed,"deep erase");
        }
        check(deep.live_count()==0 && deep.end(),"deep teardown");
        puts("PASS 20000-object chain, cycle rejection and iterative teardown");
        test_context();
        test_domains();
        test_life_ids();
        test_snapshot_ids();
        test_mirror_audit();
        puts("DONE 34 component test groups (engine hooks tested separately)");
        return 0;
    } catch (const std::exception& e) { fprintf(stderr,"FAIL %s\n",e.what()); return 1; }
}
