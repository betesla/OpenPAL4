#include "core/effects/effect_particle_message.h"
#include "core/effects/effect_cylinder.h"
#include "core/effects/effect_strip.h"
#include "core/effects/strip_queue.h"
#include "core/effects/effect_billboard.h"
#include "core/effects/effect_handle.h"
#include "core/effects/effect_sequence_anim.h"
#include "core/effects/effect_clump.h"
#include "core/effects/effect_camera_queue.h"
#include "core/effects/portable_effect_camera_object.h"
#include "core/tasks/sequence_anim_queue.h"

#include <bit>
#include <stdexcept>
#include <utility>

namespace pal4::portable {
namespace {
void Require(bool value,const char* message){if(!value)throw std::logic_error(message);}
constexpr std::uint32_t kDialogParentOwner=1u;
}

EffectVisualMessageTarget::EffectVisualMessageTarget(FacetResolver resolver,Dispatcher dispatch)
    :resolver_(std::move(resolver)),dispatcher_(std::move(dispatch)){Require(bool(resolver_)&&bool(dispatcher_),"visual MessageTask adapter is incomplete");}

void EffectVisualMessageTarget::BindMessages(ConfiguredIdReader read,
                                               MessageSender send){
    Require(bool(read)&&bool(send),"particle MessageTask receiver is incomplete");
    id_reader_=std::move(read);message_sender_=std::move(send);
}

std::uint8_t EffectVisualMessageTarget::Capabilities()const noexcept{
    return id_reader_&&message_sender_
        ?static_cast<std::uint8_t>(EffectNestedCapability::Message):0u;
}

std::uint32_t EffectVisualMessageTarget::TaskFacet(
    std::uint32_t owner,std::string_view task)const{
    if(task!="MessageTask")return 0u;
    const auto facet=resolver_(owner,task);
    if(!facet)return 0u;
    const auto [found,inserted]=owners_by_facet_.emplace(facet,owner);
    Require(inserted||found->second==owner,"particle MessageTask facet aliases another owner");
    return facet;
}

void EffectVisualMessageTarget::PlayEffect(std::uint32_t,std::uint8_t){
    throw std::logic_error("particle does not own EffectObject playback facets");
}
float EffectVisualMessageTarget::RemainingEffectTime(std::uint32_t){
    throw std::logic_error("particle does not own nested EffectObject timing");
}
void EffectVisualMessageTarget::StopEffect(std::uint32_t){
    throw std::logic_error("particle does not own EffectObject playback facets");
}

std::uint32_t EffectVisualMessageTarget::FacetOwner(std::uint32_t facet)const{
    const auto found=owners_by_facet_.find(facet);
    Require(found!=owners_by_facet_.end()&&
        resolver_(found->second,"MessageTask")==facet,
        "foreign particle MessageTask facet");
    return found->second;
}

std::int32_t EffectVisualMessageTarget::ReadConfiguredId(
    std::uint32_t owner,std::string_view key,std::int32_t fallback){
    Require(bool(id_reader_)&&bool(message_sender_),
        "particle MessageTask parent reader is not bound");
    Require(key=="ID","unsupported particle MessageTask configuration key");
    const auto facet=resolver_(owner,"MessageTask");
    Require(facet&&FacetOwner(facet)==owner,"foreign particle MessageTask owner");
    return id_reader_(owner,key,fallback);
}

void EffectVisualMessageTarget::SendMessage(
    std::uint32_t facet,std::int32_t id,std::string_view text){
    Require(bool(message_sender_),"particle MessageTask parent sender is not bound");
    (void)FacetOwner(facet);
    // Match EffectNested: the event belongs to the Dialog that owns the object
    // group, not the particle's internal RTK object token.
    dispatcher_(id,text,message_sender_);
}
EffectStripMessageTarget::EffectStripMessageTarget(EffectStrip& strip)
    :EffectVisualMessageTarget([&strip](auto owner,auto task){return strip.TaskFacet(owner,task);},
        [&strip](auto id,auto text,const auto& send){
            struct Queue final:IStripQueueRuntime {
                const MessageSender& sender;std::string_view text;
                Queue(const MessageSender& s,std::string_view t):sender(s),text(t){}
                void Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner==kDialogParentOwner && slot==12u && handle.system==owner && opaque==1u,"foreign strip message queue");
                    sender(owner,std::bit_cast<std::int32_t>(handle.id),text);
                }
                std::uint32_t Reset(EffectSystemHandleWords& handle)override{EffectHandle::Reset(handle);return 0u;}
            } queue{send,text};
            (void)strip.QueueMessage(std::bit_cast<std::uint32_t>(id),1u,queue);
        }),strip_(strip){}
void EffectStripMessageTarget::BindMessages(ConfiguredIdReader read,MessageSender send){
    strip_.BindMessageParent(kDialogParentOwner);EffectVisualMessageTarget::BindMessages(std::move(read),std::move(send));
}
EffectParticleMessageTarget::EffectParticleMessageTarget(EffectParticle& particle)
    :EffectVisualMessageTarget([&particle](auto owner,auto task){return particle.RotationTaskFacet(owner,task);},
        [](auto id,auto text,const auto& send){send(kDialogParentOwner,id,text);}){}
EffectBillboardMessageTarget::EffectBillboardMessageTarget(EffectBillboard& billboard)
    :EffectVisualMessageTarget([&billboard](auto owner,auto task){return billboard.TaskFacet(owner,task);},
        [&billboard](auto id,auto text,const auto& send){
            struct Queue final:IEffectSystemObjectFQueueRuntime {
                const MessageSender& sender;std::string_view text;
                Queue(const MessageSender& s,std::string_view t):sender(s),text(t){}
                std::uint32_t Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner==kDialogParentOwner && slot==12u && handle.system==owner && opaque==1u,"foreign billboard message queue");
                    sender(owner,std::bit_cast<std::int32_t>(handle.id),text);return 0u;
                }
                void Reset(EffectSystemHandleWords& handle)override{EffectHandle::Reset(handle);}
            } queue{send,text};
            (void)billboard.QueueMessage(std::bit_cast<std::uint32_t>(id),1u,queue);
        }),billboard_(billboard){}
void EffectBillboardMessageTarget::BindMessages(ConfiguredIdReader read,MessageSender send){
    billboard_.BindMessageParent(kDialogParentOwner);EffectVisualMessageTarget::BindMessages(std::move(read),std::move(send));
}
EffectCylinderMessageTarget::EffectCylinderMessageTarget(EffectCylinder& cylinder)
    :EffectVisualMessageTarget([&cylinder](auto owner,auto task){return cylinder.TaskFacet(owner,task);},
        [&cylinder](auto id,auto text,const auto& send){
            struct Queue final:IEffectSystemObjectFQueueRuntime {
                const MessageSender& sender;std::string_view text;
                Queue(const MessageSender& s,std::string_view t):sender(s),text(t){}
                std::uint32_t Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner==kDialogParentOwner && slot==12u && handle.system==owner && opaque==1u,"foreign cylinder message queue");
                    sender(owner,std::bit_cast<std::int32_t>(handle.id),text);return 0u;
                }
                void Reset(EffectSystemHandleWords& handle)override{EffectHandle::Reset(handle);}
            } queue{send,text};
            (void)cylinder.QueueMessage(std::bit_cast<std::uint32_t>(id),1u,queue);
        }),cylinder_(cylinder){}
void EffectCylinderMessageTarget::BindMessages(ConfiguredIdReader read,MessageSender send){
    cylinder_.BindMessageParent(kDialogParentOwner);EffectVisualMessageTarget::BindMessages(std::move(read),std::move(send));
}
EffectSequenceAnimMessageTarget::EffectSequenceAnimMessageTarget(EffectSequenceAnim& sequence)
    :EffectVisualMessageTarget(
        [&sequence](auto owner,auto task){return sequence.TaskFacet(owner,task);},
        [&sequence](auto id,auto text,const auto& send){
            struct Queue final : ISequenceAnimQueueRuntime {
                const MessageSender& sender;
                std::string_view text;
                Queue(const MessageSender& sender,std::string_view text):sender(sender),text(text){}
                void Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner==kDialogParentOwner && slot==12u && handle.system==owner && opaque==1u,"foreign sequence animation message queue");
                    sender(owner,std::bit_cast<std::int32_t>(handle.id),text);
                }
                std::uint32_t Reset(EffectSystemHandleWords& handle)override{
                    EffectHandle::Reset(handle);
                    return 0u;
                }
            } queue{send,text};
            sequence.QueueMessage(std::bit_cast<std::uint32_t>(id),1u,queue);
        }){
    sequence.BindMessageParent(kDialogParentOwner);
}
EffectClumpMessageTarget::EffectClumpMessageTarget(EffectClump& clump)
    :EffectVisualMessageTarget([&clump](auto owner,auto task){return clump.TaskFacet(owner,task);},
        [&clump](auto id,auto text,const auto& send){
            struct Queue final:IEffectSystemObjectFQueueRuntime {
                const MessageSender& sender;
                std::string_view text;
                Queue(const MessageSender& send,std::string_view value):sender(send),text(value){}
                std::uint32_t Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner && owner==handle.system && slot==12u && opaque==1u,"foreign ClumpObject message queue");
                    // The portable Clump image uses a local owner address; its
                    // registered message sender is the enclosing Dialog facet.
                    sender(kDialogParentOwner,std::bit_cast<std::int32_t>(handle.id),text);
                    return 0u;
                }
                void Reset(EffectSystemHandleWords& handle)override{EffectHandle::Reset(handle);}
            } queue{send,text};
            clump.QueueMessage(std::bit_cast<std::uint32_t>(id),1u,queue);
        }){}

EffectCameraMessageTarget::EffectCameraMessageTarget(EffectCameraObject& camera)
    :EffectVisualMessageTarget([&camera](auto owner,auto task){return camera.TaskFacet(owner,task);},
        [&camera](auto id,auto text,const auto& send){
            struct Queue final:IEffectSystemObjectFQueueRuntime {
                const MessageSender& sender;
                std::string_view text;
                Queue(const MessageSender& target,std::string_view message):sender(target),text(message){}
                std::uint32_t Dispatch(std::uint32_t owner,std::uint32_t slot,EffectSystemHandleWords handle,std::uint32_t opaque)override{
                    Require(owner && owner==handle.system && slot==12u && opaque==1u,"foreign CameraObject message queue");
                    sender(kDialogParentOwner,std::bit_cast<std::int32_t>(handle.id),text);
                    return 0u;
                }
                void Reset(EffectSystemHandleWords& handle)override{EffectHandle::Reset(handle);}
            } queue{send,text};
            (void)EffectCameraQueue::Add(camera.State(),std::bit_cast<std::uint32_t>(id),1u,queue);
        }){}
} // namespace pal4::portable
