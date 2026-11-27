#pragma once

#ifdef XRGAME_EXPORTS
#include "../xrGame/coop_capture_boundary.h"
#endif

// Stack positions are explicit: self=1 for methods/properties; static outputs
// use their argument positions. auto_set's index_map does not map self to 1.
// Keep the original converters, getters and reference-return policies intact.
template<class T, int StackIndex = 1>
struct script_capture_write_policy
{
    static void postcall(lua_State* L, const luabind::index_map&)
    {
#ifdef XRGAME_EXPORTS
        if (!coop_world_capture_writes_active()) return;
        typename luabind::detail::default_policy::template generate_converter<
            T*, luabind::detail::Direction::lua_to_cpp>::type converter;
        T* object = converter.apply(L, LUABIND_DECORATE_TYPE(T*), StackIndex);
        coop_world_capture_address_write(object);
#else
        (void)L;
#endif
    }
};

template<class T, int StackIndex = 1>
luabind::detail::policy_cons<script_capture_write_policy<T, StackIndex>> script_capture_write()
{
    return {};
}
