#include <stdexcept>
#include "../rw.h"

namespace rw {
namespace vulkan {
namespace {

void submitAtomic(ObjPipeline *pipeline, Atomic *atomic)
{
	auto *geometry = atomic->geometry;
	if(!geometry || (geometry->flags & Geometry::NATIVE))
		throw std::runtime_error("Vulkan atomic submission requires portable geometry");
	if(geometry->numVertices != 0 &&
	   (!geometry->morphTargets || !geometry->morphTargets[0].vertices))
		throw std::runtime_error("Vulkan atomic submission requires CPU vertex positions");

	auto kind = AtomicPipeline::Default;
	if(pipeline->pluginID == ID_SKIN)
		kind = AtomicPipeline::Skin;
	else if(pipeline->pluginID == ID_MATFX)
		kind = AtomicPipeline::MatFX;
	const auto& submission = engine->vulkanSubmission;
	submission.submitAtomic(submission.hostContext, atomic, kind);
}

ObjPipeline *createPipeline(uint32 pluginId, uint32 pluginData)
{
	auto *pipeline = ObjPipeline::create();
	pipeline->init(PLATFORM_VULKAN);
	pipeline->pluginID = pluginId;
	pipeline->pluginData = pluginData;
	pipeline->impl.render = submitAtomic;
	return pipeline;
}

void *openDefault(void *object, int32, int32)
{
	auto *driver = static_cast<Driver*>(object);
	driver->defaultPipeline = createPipeline(0, 0);
	return object;
}

void *closeDefault(void *object, int32, int32)
{
	auto *driver = static_cast<Driver*>(object);
	driver->defaultPipeline->destroy();
	driver->defaultPipeline = engine->dummyDefaultPipeline;
	return object;
}

void *openSkin(void *object, int32, int32)
{
	skinGlobals.pipelines[PLATFORM_VULKAN] = createPipeline(ID_SKIN, 1);
	return object;
}

void *closeSkin(void *object, int32, int32)
{
	skinGlobals.pipelines[PLATFORM_VULKAN]->destroy();
	skinGlobals.pipelines[PLATFORM_VULKAN] = nil;
	return object;
}

void *openMatFX(void *object, int32, int32)
{
	matFXGlobals.pipelines[PLATFORM_VULKAN] = createPipeline(ID_MATFX, 0);
	return object;
}

void *closeMatFX(void *object, int32, int32)
{
	matFXGlobals.pipelines[PLATFORM_VULKAN]->destroy();
	matFXGlobals.pipelines[PLATFORM_VULKAN] = nil;
	return object;
}

}

void registerDefaultPipeline()
{
	Driver::registerPlugin(PLATFORM_VULKAN, 0, PLATFORM_VULKAN, openDefault, closeDefault);
}

void registerSkinPipeline()
{
	Driver::registerPlugin(PLATFORM_VULKAN, 0, ID_SKIN, openSkin, closeSkin);
}

void registerMatFXPipeline()
{
	Driver::registerPlugin(PLATFORM_VULKAN, 0, ID_MATFX, openMatFX, closeMatFX);
}

}
}
