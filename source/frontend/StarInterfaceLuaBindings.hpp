#ifndef STAR_INTERFACE_LUA_BINDINGS_HPP
#define STAR_INTERFACE_LUA_BINDINGS_HPP

#include "StarLua.hpp"
#include "StarRenderer.hpp"

namespace Star {

STAR_CLASS(MainInterface);
STAR_CLASS(WorldCamera);
STAR_CLASS(WorldPainter);
STAR_CLASS(WorldClient);

struct ShaderPipelineHooks {
  function<RendererPtr()> renderer;
  function<unsigned()> framesSkipped;
  function<void(String const&, bool, Maybe<bool>)> setPostProcessGroupEnabled;
  function<bool(String const&)> postProcessGroupEnabled;
  function<Json()> postProcessGroups;
  function<void(String const&, unsigned)> setPostProcessLayerPasses;
  function<void()> reloadShaders;
};

namespace LuaBindings {
  void setShaderPipelineHooks(ShaderPipelineHooks hooks);
  LuaCallbacks makeChatCallbacks(MainInterface* mainInterface, bool removeHoakyCallbacks = false);
  LuaCallbacks makeClipboardCallbacks(MainInterface* mainInterface);
  LuaCallbacks makeInterfaceCallbacks(MainInterface* mainInterface, bool unsafeVersion = false);
  // [OpenStarbound] Kae: Add camera bindings.
  LuaCallbacks makeCameraCallbacks(WorldCamera* camera);
  LuaCallbacks makeRenderingCallbacks(WorldPainter* worldPainter = nullptr);
} // namespace LuaBindings

} // namespace Star

#endif
