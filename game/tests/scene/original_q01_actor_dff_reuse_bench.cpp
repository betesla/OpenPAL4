#include "core/characters/actor_dff_source.h"
#include "core/characters/actor_playback.h"
#include "core/scene/arena.h"
#include "core/scene/arena_source.h"
#include "core/resources/dff_collision.h"
#include "core/resources/original_database.h"
#include "core/resources/texture_blocks.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

using namespace pal4::portable;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F> std::uint64_t TimeUs(F&& action){
    const auto start=std::chrono::steady_clock::now();action();
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now()-start).count());
}
template<class F> std::uint64_t MedianUs(F&& action,unsigned repeats){
    std::vector<std::uint64_t> samples;samples.reserve(repeats);
    for(unsigned i=0;i<repeats;++i)samples.push_back(TimeUs(action));
    std::sort(samples.begin(),samples.end());return samples[samples.size()/2];
}
std::size_t CountText(std::string_view text,std::string_view needle){
    std::size_t count=0,offset=0;
    while((offset=text.find(needle,offset))!=std::string_view::npos){++count;offset+=needle.size();}
    return count;
}
using Key=std::tuple<const ArenaSource*,std::string,std::string,std::string,bool>;
Key MakeKey(const ArenaSource& source,const SceneGob& gob){
    return {&source,gob.resource_directory,gob.model,gob.variant,true};
}
std::string PackageName(std::string_view directory){
    std::string lower(directory);for(auto& c:lower)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
    if(lower.starts_with("gamedata\\palactor\\"))return "palactor.cpk";
    if(lower.starts_with("gamedata\\palobject\\"))return "palobject.cpk";
    if(lower.starts_with("gamedata\\palweapon\\"))return "palweapon.cpk";
    if(lower.starts_with("gamedata\\palworld\\combatworld\\")){
        constexpr std::string_view base="gamedata\\palworld\\combatworld\\";
        const auto end=lower.find('\\',base.size());if(end==std::string::npos)throw std::runtime_error("incomplete CombatWorld resource path");
        return "PALWorld/CombatWorld/"+lower.substr(base.size(),end-base.size())+".cpk";
    }
    if(lower.starts_with("gamedata\\palworld\\")){
        constexpr std::string_view base="gamedata\\palworld\\";
        const auto end=lower.find('\\',base.size());if(end==std::string::npos)throw std::runtime_error("incomplete PALWorld resource path");
        return "PALWorld/"+lower.substr(base.size(),end-base.size())+".cpk";
    }
    throw std::runtime_error("unexpected Q01 original GOB resource package: "+std::string(directory));
}
std::string MemberName(std::string directory,std::string_view model){
    if(!directory.empty()&&(directory.back()=='\\'||directory.back()=='/'))directory.pop_back();
    const auto separator=directory.find_last_of("\\/");
    const auto prefix=directory.substr(separator==std::string::npos?0:separator+1);
    return prefix+"\\"+std::string(model)+".dff";
}
std::string ReadToken(std::string_view directory,std::string_view model){
    std::ostringstream token;token<<"\"member\":"<<std::quoted(MemberName(std::string(directory),model))
        <<",\"source\":"<<std::quoted(PackageName(directory));return token.str();
}
std::size_t AddCost(std::size_t total,std::size_t amount){
    if(amount>std::numeric_limits<std::size_t>::max()-total)return std::numeric_limits<std::size_t>::max();
    return total+amount;
}
std::size_t ActorStorageEstimate(const Actor& actor){
    std::size_t bytes=sizeof(actor);
    bytes=AddCost(bytes,actor.mesh.vertices.capacity()*sizeof(Vertex));
    bytes=AddCost(bytes,actor.mesh.draws.capacity()*sizeof(Draw));
    bytes=AddCost(bytes,actor.mesh.atomic_centers.capacity()*sizeof(std::array<float,3>));
    for(const auto& draw:actor.mesh.draws)for(const auto& name:draw.uv_animations)bytes=AddCost(bytes,name.capacity());
    for(const auto& image:actor.mesh.textures){
        bytes=AddCost(bytes,image.rgba.capacity());
        if(image.blocks)for(const auto& level:image.blocks->levels)bytes=AddCost(bytes,level.capacity());
    }
    if(actor.dff_source){
        bytes=AddCost(bytes,actor.dff_source->bytes.capacity());
        bytes=AddCost(bytes,actor.dff_source->hierarchy.capacity()*sizeof(std::uint32_t));
        for(const auto& texture:actor.dff_source->textures)bytes=AddCost(bytes,texture.name.capacity()+sizeof(texture.texture));
    }
    bytes=AddCost(bytes,actor.frames.capacity()*sizeof(ActorFrame));
    bytes=AddCost(bytes,actor.palettes.capacity()*sizeof(SkinPalette));
    bytes=AddCost(bytes,actor.influences.capacity()*sizeof(SkinInfluence));
    for(const auto& clip:actor.clips){
        bytes=AddCost(bytes,clip.name.capacity());
        bytes=AddCost(bytes,clip.tracks.capacity()*sizeof(AnimationTrack));
        for(const auto& track:clip.tracks)bytes=AddCost(bytes,track.keys.capacity()*sizeof(AnimationKey));
    }
    bytes=AddCost(bytes,actor.atomic_spheres.capacity()*sizeof(ActorAtomicSphere));
    if(actor.bind_vertices)for(const auto& geometry:*actor.bind_vertices)bytes=AddCost(bytes,geometry.capacity()*sizeof(std::array<float,3>));
    if(actor.bind_normals)bytes=AddCost(bytes,actor.bind_normals->capacity()*sizeof(std::array<float,3>));
    return bytes;
}
class DecodedActorCache {
public:
    static constexpr std::size_t kByteLimit=64u*1024u*1024u;
    static constexpr std::size_t kEntryLimit=64;
    std::optional<Actor> Copy(const Key& key){
        const auto found=entries_.find(key);if(found==entries_.end())return {};
        found->second.last_use=++clock_;++hits_;
        Actor copy=*found->second.actor;
        Check(!copy.frames.empty() && !found->second.actor->frames.empty(),"decoded actor copy lost its frame tree");
        Check(copy.frames.data()!=found->second.actor->frames.data(),"decoded actor copy aliases mutable frames");
        if(!copy.mesh.vertices.empty())Check(copy.mesh.vertices.data()!=found->second.actor->mesh.vertices.data(),"decoded actor copy aliases mutable vertices");
        if(!copy.mesh.textures.empty()&&!copy.mesh.textures.front().rgba.empty())
            Check(copy.mesh.textures.front().rgba.data()!=found->second.actor->mesh.textures.front().rgba.data(),"decoded actor copy aliases mutable pixels");
        return copy;
    }
    void Remember(const Key& key,const Actor& actor){
        if(entries_.contains(key))return;
        const auto bytes=ActorStorageEstimate(actor);if(!bytes || bytes>kByteLimit)return;
        while(entries_.size()>=kEntryLimit || bytes_>kByteLimit-bytes){
            if(entries_.empty())return;
            const auto oldest=std::min_element(entries_.begin(),entries_.end(),[](const auto& a,const auto& b){return a.second.last_use<b.second.last_use;});
            bytes_-=oldest->second.bytes;entries_.erase(oldest);++evictions_;
        }
        entries_.emplace(key,Entry{std::make_shared<const Actor>(actor),bytes,++clock_});
        bytes_+=bytes;++insertions_;
    }
    std::shared_ptr<const Actor> Find(const Key& key)const{
        const auto found=entries_.find(key);return found==entries_.end()?std::shared_ptr<const Actor>{}:found->second.actor;
    }
    std::size_t Bytes()const noexcept{return bytes_;}
    std::size_t Entries()const noexcept{return entries_.size();}
    std::uint64_t Hits()const noexcept{return hits_;}
    std::uint64_t Insertions()const noexcept{return insertions_;}
    std::uint64_t Evictions()const noexcept{return evictions_;}
private:
    struct Entry {std::shared_ptr<const Actor> actor;std::size_t bytes{};std::uint64_t last_use{};};
    std::map<Key,Entry> entries_;
    std::size_t bytes_{};
    std::uint64_t clock_{},hits_{},insertions_{},evictions_{};
};
struct Hash64 {
    std::uint64_t value{14695981039346656037ull};
    void Bytes(const void* data,std::size_t size){
        const auto* bytes=static_cast<const std::uint8_t*>(data);
        for(std::size_t i=0;i<size;++i){value^=bytes[i];value*=1099511628211ull;}
    }
    template<class T> void Scalar(const T& item){static_assert(std::is_trivially_copyable_v<T>);Bytes(&item,sizeof(item));}
    template<class T> void Raw(const std::vector<T>& items){Scalar(items.size());if(!items.empty())Bytes(items.data(),items.size()*sizeof(T));}
    void Text(std::string_view text){Scalar(text.size());if(!text.empty())Bytes(text.data(),text.size());}
};
void HashTexture(Hash64& h,const Texture& image){
    h.Scalar(image.width);h.Scalar(image.height);h.Scalar(image.alpha);h.Scalar(image.filter);h.Scalar(image.address);h.Raw(image.rgba);
    h.Scalar(bool(image.blocks));if(image.blocks){h.Scalar(image.blocks->compression);h.Scalar(image.blocks->levels.size());for(const auto& level:image.blocks->levels)h.Raw(level);}
}
void HashScene(Hash64& h,const Scene& scene){
    h.Scalar(scene.minimum);h.Scalar(scene.maximum);h.Scalar(scene.saturation);h.Scalar(scene.brightness);
    h.Scalar(scene.vertices.size());for(const auto& vertex:scene.vertices){h.Bytes(vertex.position,sizeof(vertex.position));h.Bytes(vertex.uv0,sizeof(vertex.uv0));h.Bytes(vertex.uv1,sizeof(vertex.uv1));h.Bytes(vertex.color,sizeof(vertex.color));}
    h.Scalar(scene.draws.size());for(const auto& draw:scene.draws){h.Scalar(draw.first);h.Scalar(draw.count);h.Scalar(draw.diffuse);h.Scalar(draw.lightmap);h.Bytes(draw.color,sizeof(draw.color));for(const auto& name:draw.uv_animations)h.Text(name);}
    h.Raw(scene.atomic_centers);h.Scalar(scene.textures.size());for(const auto& texture:scene.textures)HashTexture(h,texture);
    h.Scalar(bool(scene.uv_dictionary));if(scene.uv_dictionary){h.Scalar(scene.uv_dictionary->size());if(!scene.uv_dictionary->empty())h.Bytes(scene.uv_dictionary->data(),scene.uv_dictionary->size());}
    h.Scalar(bool(scene.uv_bindings));if(scene.uv_bindings){
        h.Scalar(scene.uv_bindings->materials.size());for(const auto& material:scene.uv_bindings->materials)for(const auto& name:material)h.Text(name);
        h.Raw(scene.uv_bindings->traversal);h.Raw(scene.uv_bindings->draw_materials);
    }
}
void HashActor(Hash64& h,const Actor& actor){
    HashScene(h,actor.mesh);h.Scalar(bool(actor.dff_source));
    if(actor.dff_source){h.Raw(actor.dff_source->bytes);h.Raw(actor.dff_source->hierarchy);h.Scalar(actor.dff_source->textures.size());for(const auto& texture:actor.dff_source->textures){h.Text(texture.name);h.Scalar(texture.texture);}}
    h.Scalar(bool(actor.borrowed_skin_bind_frames));if(actor.borrowed_skin_bind_frames)h.Raw(*actor.borrowed_skin_bind_frames);
    h.Scalar(actor.frames.size());for(const auto& frame:actor.frames){h.Scalar(frame.parent);h.Scalar(frame.local);}
    h.Scalar(actor.palettes.size());for(const auto& palette:actor.palettes){h.Scalar(palette.frame);h.Scalar(palette.inverse_bind);}
    h.Scalar(actor.influences.size());for(const auto& influence:actor.influences){h.Scalar(influence.bones);h.Scalar(influence.weights);}
    h.Scalar(actor.clips.size());for(const auto& clip:actor.clips){h.Text(clip.name);h.Scalar(clip.duration);h.Scalar(clip.tracks.size());for(const auto& track:clip.tracks){h.Scalar(track.frame);h.Scalar(track.keys.size());for(const auto& key:track.keys){h.Scalar(key.time);h.Scalar(key.rotation);h.Scalar(key.translation);}}}
    h.Scalar(bool(actor.clip_loader));
    h.Scalar(actor.atomic_spheres.size());for(const auto& sphere:actor.atomic_spheres){h.Scalar(sphere.frame);h.Scalar(sphere.sphere);}
    h.Scalar(bool(actor.bind_vertices));if(actor.bind_vertices){h.Scalar(actor.bind_vertices->size());for(const auto& geometry:*actor.bind_vertices)h.Raw(geometry);}
    h.Scalar(bool(actor.bind_normals));if(actor.bind_normals)h.Raw(*actor.bind_normals);
    h.Scalar(bool(actor.render_bindings));if(actor.render_bindings){const auto& b=*actor.render_bindings;
        h.Scalar(b.materials.size());for(const auto& v:b.materials)h.Scalar(v);
        h.Scalar(b.geometry_materials.size());for(const auto& v:b.geometry_materials)h.Raw(v);h.Raw(b.geometry_flags);
        h.Scalar(bool(b.geometry_user_data));if(b.geometry_user_data){h.Scalar(b.geometry_user_data->size());for(const auto& geometry:*b.geometry_user_data){h.Scalar(geometry.size());for(const auto& data:geometry){h.Text(data.name);h.Scalar(data.format);h.Raw(data.words);h.Scalar(data.strings.size());for(const auto& s:data.strings)h.Text(s);}}}
        h.Scalar(bool(b.atomic_frames));if(b.atomic_frames)h.Raw(*b.atomic_frames);
        h.Scalar(b.atomics.size());for(const auto& v:b.atomics){h.Scalar(v.geometry);h.Scalar(v.flags);}
        h.Scalar(b.draws.size());for(const auto& v:b.draws){h.Scalar(v.atomic);h.Scalar(v.material_slot);}
        h.Scalar(bool(b.material_surface_properties));if(b.material_surface_properties){h.Scalar(b.material_surface_properties->size());for(const auto& v:*b.material_surface_properties)h.Scalar(v);}
        h.Scalar(bool(b.material_uv_animations));if(b.material_uv_animations){h.Scalar(b.material_uv_animations->size());for(const auto& v:*b.material_uv_animations)for(const auto& s:v)h.Text(s);}
    }
}
void HashCollision(Hash64& h,const ObjectCollisionGeometry& collision){
    h.Scalar(collision.atomics.size());for(const auto& atomic:collision.atomics){h.Scalar(atomic.frame);h.Scalar(atomic.flags);h.Scalar(atomic.triangles.size());
        for(const auto& triangle:atomic.triangles){h.Scalar(triangle.points);h.Scalar(triangle.atomic);h.Scalar(triangle.material);h.Scalar(triangle.triangle);h.Scalar(triangle.attributes_known);h.Scalar(bool(triangle.rgba));if(triangle.rgba)h.Scalar(*triangle.rgba);}
    }
}
void HashTriangles(Hash64& h,const std::vector<CollisionTriangle>& triangles){
    h.Scalar(triangles.size());for(const auto& triangle:triangles){h.Scalar(triangle.points);h.Scalar(triangle.atomic);h.Scalar(triangle.material);h.Scalar(triangle.triangle);h.Scalar(triangle.attributes_known);h.Scalar(bool(triangle.rgba));if(triangle.rgba)h.Scalar(*triangle.rgba);}
}
std::uint64_t ResourceDigest(const ArenaResources& arena){
    Hash64 h;h.Scalar(arena.description.id);h.Scalar(arena.description.type);h.Scalar(arena.description.earthball);h.Text(arena.description.world);h.Text(arena.description.scene);h.Text(arena.description.title);
    for(const auto& camera:arena.description.camera_files)h.Text(camera);
    for(const auto& kind:arena.description.environment_files)h.Text(kind);
    HashScene(h,arena.world);HashTriangles(h,arena.collision.floor);HashTriangles(h,arena.collision.wall);
    h.Scalar(arena.environment.size());for(const auto& layer:arena.environment){h.Text(layer.kind);HashScene(h,layer.mesh);}
    h.Scalar(arena.actors.size());for(const auto& entry:arena.actors){
        h.Text(entry.name);h.Text(entry.animation);HashActor(h,entry.actor);h.Scalar(entry.position);h.Scalar(entry.rotation);h.Scalar(entry.scale);h.Scalar(entry.state);h.Scalar(bool(entry.gob_type));if(entry.gob_type)h.Scalar(*entry.gob_type);
        h.Scalar(bool(entry.collision));if(entry.collision)HashCollision(h,*entry.collision);
    }
    h.Scalar(arena.catalog.npcs.size());h.Scalar(arena.catalog.gobs.size());h.Scalar(arena.catalog.monsters.size());h.Scalar(arena.catalog.paths.size());h.Scalar(arena.catalog.events.size());
    for(const auto& collision:arena.event_collisions){h.Scalar(bool(collision));if(collision)HashCollision(h,*collision);}
    h.Scalar(arena.monsters_verified_empty);h.Scalar(arena.monster_pursuit_stopped);return h.value;
}
struct ModeStats {
    std::uint64_t actor_loader_calls{},actor_decode_us{},actor_copy_us{};
    std::uint64_t collision_cpk_reads{},collision_cpk_bytes{},collision_raw_reuses{},collision_raw_bytes_reused{},collision_parse_us{};
    std::uint64_t actor_raw_bytes{},load_us{};
    std::size_t gob_instances{},unique_keys{};
    std::uint64_t cache_hits{},cache_inserts{},cache_evictions{};
    std::size_t cache_bytes{},cache_entries{};
};
struct LoadResult {
    std::shared_ptr<ArenaSource> source;
    ArenaResources arena;
    std::string report;
    std::uint64_t digest{};
    ModeStats stats;
};
enum class Mode {baseline,raw_bytes,decoded_actor};
std::string_view ModeName(Mode mode){return mode==Mode::baseline?"baseline":mode==Mode::raw_bytes?"raw-bytes":"decoded-actor";}
LoadResult LoadQ01(const std::filesystem::path& game_data,const OriginalDatabaseCatalogs& database,Mode mode){
    auto source=std::make_shared<ArenaSource>(game_data);DecodedActorCache cache;ModeStats stats;
    std::map<Key,std::size_t> key_instances,actor_loads_by_key,collision_reads_by_key;
    std::optional<Key> last_key;std::shared_ptr<const ActorDffSource> last_dff;
    const auto key_for=[&](const SceneGob& gob){return MakeKey(*source,gob);};
    const auto read=[&](std::string_view member){return source->Read(member);};
    const auto load_start=std::chrono::steady_clock::now();
    LoadResult result;
    result.arena=LoadArenaResources("Q01","Q01",read,
        [&]{return source->ReadOriginalCollision("Q01","Q01");},true,
        [&](const SceneGob& gob,const auto& actor_dff){
            const auto key=key_for(gob);std::optional<std::vector<std::uint8_t>> bytes;
            if(mode!=Mode::baseline && actor_dff && last_key && *last_key==key && last_dff && actor_dff==last_dff){
                ++stats.collision_raw_reuses;stats.collision_raw_bytes_reused+=last_dff->bytes.size();
                const auto parse_start=std::chrono::steady_clock::now();auto geometry=source->ReadOriginalObjectCollision(gob,actor_dff);
                stats.collision_parse_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-parse_start).count());
                return geometry;
            }
            bytes=source->ReadObjectMember(gob.resource_directory,gob.model+".dff");
            if(!bytes)throw std::runtime_error("original object collision DFF is missing");
            ++stats.collision_cpk_reads;stats.collision_cpk_bytes+=bytes->size();
            ++collision_reads_by_key[key];
            const auto parse_start=std::chrono::steady_clock::now();auto geometry=ReadDffObjectCollision(*bytes);
            stats.collision_parse_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-parse_start).count());
            return geometry;
        },
        [&]{return source->ReadOriginalDescription("Q01","Q01",database.scenes);},
        [&](std::string_view kind){return source->ReadOriginalEnvironment("Q01","Q01",kind);},
        [&]{return source->ReadOriginalWorld("Q01","Q01");},
        [&](const SceneNpc& npc){return source->ReadOriginalActorResource("gamedata\\PALActor\\"+npc.resource+"\\",npc.resource,{},true);},
        [&](const SceneGob& gob){
            ++stats.gob_instances;const auto key=key_for(gob);++key_instances[key];
            if(mode==Mode::decoded_actor){
                const auto copy_start=std::chrono::steady_clock::now();auto copy=cache.Copy(key);
                stats.actor_copy_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-copy_start).count());
                if(copy){last_key=key;last_dff=copy->dff_source;return std::move(*copy);}
            }
            ++stats.actor_loader_calls;const auto start=std::chrono::steady_clock::now();
            auto actor=source->ReadOriginalActorResource(gob.resource_directory,gob.model,gob.variant,true);
            stats.actor_decode_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());
            ++actor_loads_by_key[key];
            if(actor.dff_source)stats.actor_raw_bytes+=actor.dff_source->bytes.size();
            if(mode==Mode::decoded_actor){const auto copy_start=std::chrono::steady_clock::now();cache.Remember(key,actor);
                stats.actor_copy_us+=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-copy_start).count());}
            last_key=key;last_dff=actor.dff_source;return actor;
        });
    stats.load_us=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-load_start).count());
    for(const auto& [key,count]:key_instances){(void)count;(void)key;++stats.unique_keys;}
    stats.cache_hits=cache.Hits();stats.cache_inserts=cache.Insertions();stats.cache_evictions=cache.Evictions();stats.cache_bytes=cache.Bytes();stats.cache_entries=cache.Entries();
    std::map<std::pair<std::string,std::string>,std::size_t> expected_reads_by_member;
    for(const auto& [key,count]:key_instances){
        (void)count;
        const auto& [identity,directory,model,variant,lazy]=key;(void)identity;(void)variant;(void)lazy;
        expected_reads_by_member[{PackageName(directory),MemberName(directory,model)}]+=
            actor_loads_by_key[key]+collision_reads_by_key[key];
    }
    std::ostringstream source_report;source->WriteReport(source_report);
    for(const auto& [source_member,expected_reads]:expected_reads_by_member){
        std::ostringstream token;token<<"\"member\":"<<std::quoted(source_member.second)<<",\"source\":"<<std::quoted(source_member.first);
        const auto actual=CountText(source_report.str(),token.str());
        if(actual!=expected_reads)throw std::runtime_error("Q01 duplicate GOB DFF count mismatch: mode="+
            std::string(mode==Mode::baseline?"baseline":mode==Mode::raw_bytes?"raw-bytes":"decoded-actor")+
            " member="+source_member.first+":"+source_member.second+" expected="+std::to_string(expected_reads)+" actual="+std::to_string(actual));
    }
    result.report.reserve(96u*1024u);std::ostringstream arena_report;WriteArenaReport(arena_report,result.arena);result.report=arena_report.str();
    result.source=std::move(source);result.digest=ResourceDigest(result.arena);result.stats=stats;return result;
}
void CheckCollisionProvenanceFallback(const std::filesystem::path& game_data,const std::vector<SceneGob>& gobs){
    const SceneGob* first=nullptr;const SceneGob* different_model=nullptr;
    for(const auto& gob:gobs)if(gob.type!=8){
        if(!first)first=&gob;
        else if(gob.model!=first->model || gob.resource_directory!=first->resource_directory){different_model=&gob;break;}
    }
    Check(first&&different_model,"Q01 needs two original GOB DFF members for provenance isolation");
    ArenaSource source(game_data);
    const auto actor=source.ReadOriginalActorResource(first->resource_directory,first->model,first->variant,true);
    Check(bool(actor.dff_source),"original Q01 actor has no retained DFF source");
    const auto own=source.ReadOriginalObjectCollision(*first,actor.dff_source);
    Check(!own.atomics.empty(),"provenance-backed Q01 object collision is empty");
    std::ostringstream own_report;source.WriteReport(own_report);
    const auto first_token=ReadToken(first->resource_directory,first->model);
    Check(CountText(own_report.str(),first_token)==1,"matching actor provenance repeated its original DFF read");

    ArenaSource reference(game_data);
    const auto expected_bytes=reference.ReadObjectMember(different_model->resource_directory,different_model->model+".dff");
    Check(expected_bytes.has_value(),"Q01 isolation reference DFF is missing");
    const auto expected=ReadDffObjectCollision(*expected_bytes);
    const auto isolated=source.ReadOriginalObjectCollision(*different_model,actor.dff_source);
    Hash64 expected_hash,isolated_hash;HashCollision(expected_hash,expected);HashCollision(isolated_hash,isolated);
    Check(expected_hash.value==isolated_hash.value,"different-model provenance bypassed its own original collision DFF");
    std::ostringstream mismatch_report;source.WriteReport(mismatch_report);
    const auto different_token=ReadToken(different_model->resource_directory,different_model->model);
    Check(CountText(mismatch_report.str(),different_token)==1,"different-model provenance did not perform exactly one real CPK read");

    const auto first_bytes=reference.ReadObjectMember(first->resource_directory,first->model+".dff");
    Check(first_bytes.has_value(),"Q01 foreign-source reference DFF is missing");
    Hash64 first_hash;HashCollision(first_hash,ReadDffObjectCollision(*first_bytes));
    ArenaSource stale(game_data);
    const auto older=stale.ReadOriginalActorResource(first->resource_directory,first->model,first->variant,true);
    const auto newer=stale.ReadOriginalActorResource(first->resource_directory,first->model,first->variant,true);
    Check(older.dff_source && newer.dff_source && older.dff_source!=newer.dff_source,
        "repeated original actor load did not create a distinct DFF descriptor for stale-provenance coverage");
    const auto stale_collision=stale.ReadOriginalObjectCollision(*first,older.dff_source);
    Hash64 stale_hash;HashCollision(stale_hash,stale_collision);
    Check(stale_hash.value==first_hash.value,"stale same-member provenance did not fall back to the requested original DFF");
    std::ostringstream stale_report;stale.WriteReport(stale_report);
    Check(CountText(stale_report.str(),first_token)==3,
        "stale same-member provenance did not record both actor reads plus its real collision DFF read");

    ArenaSource lifecycle(game_data);
    std::optional<SceneGob> static_gob;Actor static_actor;
    for(const auto& gob:gobs)if(gob.type!=8){
        auto candidate=lifecycle.ReadOriginalActorResource(gob.resource_directory,gob.model,gob.variant,true);
        if(candidate.clips.empty() && !candidate.clip_loader){static_gob=gob;static_actor=std::move(candidate);break;}
        candidate=Actor{};
        (void)lifecycle.ReleaseUnusedArchives();
    }
    Check(static_gob.has_value() && static_actor.dff_source,
        "Q01 has no static original GOB Actor without clips for archive-release coverage");
    const auto static_token=ReadToken(static_gob->resource_directory,static_gob->model);
    std::ostringstream static_before_release;lifecycle.WriteReport(static_before_release);
    Check(CountText(static_before_release.str(),static_token)==1,"static actor source DFF was not read exactly once before archive release");
    Check(lifecycle.ReleaseUnusedArchives()==1,"static actor archive remained mounted after its only archive owner was released");
    ArenaSource static_reference(game_data);
    const auto static_bytes=static_reference.ReadObjectMember(static_gob->resource_directory,static_gob->model+".dff");
    Check(static_bytes.has_value(),"static GOB reference DFF is missing");
    Hash64 static_expected_hash;HashCollision(static_expected_hash,ReadDffObjectCollision(*static_bytes));
    const auto static_collision=lifecycle.ReadOriginalObjectCollision(*static_gob,static_actor.dff_source);
    Hash64 static_actual_hash;HashCollision(static_actual_hash,static_collision);
    Check(static_actual_hash.value==static_expected_hash.value,
        "collision after archive release differs from the static GOB original DFF");
    std::ostringstream static_after_release;lifecycle.WriteReport(static_after_release);
    Check(CountText(static_after_release.str(),static_token)==2,
        "static actor provenance survived archive release instead of performing one real collision read");

    ArenaSource missing(game_data);
    const auto missing_collision=missing.ReadOriginalObjectCollision(*first,{});
    Hash64 missing_hash;HashCollision(missing_hash,missing_collision);
    Check(missing_hash.value==first_hash.value,"missing actor provenance did not fall back to the requested original DFF");
    std::ostringstream missing_report;missing.WriteReport(missing_report);
    Check(CountText(missing_report.str(),first_token)==1,"missing actor provenance did not perform exactly one real CPK read");
    ArenaSource foreign(game_data);
    const auto foreign_collision=foreign.ReadOriginalObjectCollision(*first,actor.dff_source);
    Hash64 foreign_hash;HashCollision(foreign_hash,foreign_collision);
    Check(foreign_hash.value==first_hash.value,"foreign ArenaSource provenance did not fall back to the requested original DFF");
    std::ostringstream foreign_report;foreign.WriteReport(foreign_report);
    Check(CountText(foreign_report.str(),first_token)==1,"foreign ArenaSource provenance did not perform exactly one real CPK read");
}
std::uint64_t Median(std::vector<std::uint64_t> values){Check(!values.empty(),"empty timing sample");std::sort(values.begin(),values.end());return values[values.size()/2];}
void CheckIndependentActorCopies(ArenaResources& arena){
    for(std::size_t i=0;i<arena.actors.size();++i)if(arena.actors[i].gob_type && arena.actors[i].actor.dff_source){
        for(std::size_t j=i+1;j<arena.actors.size();++j)if(arena.actors[j].gob_type&&arena.actors[j].actor.dff_source&&
            arena.actors[i].actor.dff_source==arena.actors[j].actor.dff_source){
            auto& a=arena.actors[i].actor;const auto& b=arena.actors[j].actor;
            Check(&a!=&b && a.dff_source==b.dff_source,"duplicate GOBs do not have distinct Actor values over shared immutable DFF data");
            Check(a.frames.data()!=b.frames.data()&&a.mesh.vertices.data()!=b.mesh.vertices.data(),"duplicate GOBs share mutable actor state");
            if(arena.actors[i].collision&&arena.actors[j].collision)
                Check(arena.actors[i].collision->atomics.data()!=arena.actors[j].collision->atomics.data(),"duplicate GOBs share mutable collision owners");
            const auto original=b.frames.front().local[12];a.frames.front().local[12]=original+123.f;
            Check(b.frames.front().local[12]==original,"per-instance actor-root mutation leaked into another GOB");
            a.frames.front().local[12]=original;
            return;
        }
    }
    throw std::runtime_error("Q01 has no duplicate Actor model to validate instance independence");
}
bool CheckIndependentPlayback(const ArenaResources& arena,ArenaSource& source){
    for(const auto& gob:arena.catalog.gobs){
        const Actor* first=nullptr;const Actor* second=nullptr;
        for(const auto& entry:arena.actors)if(entry.gob_type==gob.type&&entry.name==gob.name){
            if(!first)first=&entry.actor;else if(entry.actor.dff_source==first->dff_source)second=&entry.actor;
        }
        if(!first||!second||first->clips.empty())continue;
        const auto read=[&](std::string_view member)->std::optional<std::vector<std::uint8_t>>{
            const auto prefix=gob.model+"\\";Check(member.starts_with(prefix),"GOB action reader prefix differs from its model key");
            return source.ReadObjectMember(gob.resource_directory,member.substr(prefix.size()));
        };
        ActorPlayback a(*first,gob.model,read),b(*second,gob.model,read);
        const auto& action=first->clips.front().name;
        Check(a.Select(action)&&b.Select(action),"cached actor template changed a selectable GOB action");
        a.SetPause(true);a.Advance(.2f);b.Advance(.2f);
        Check(a.Action()==action&&b.Action()==action&&a.Time()!=b.Time(),"GOB playback action/time state leaked between actor instances");
        return true;
    }
    (void)source;
    return false;
}
}
int main(int argc,char** argv){
    try{
        const bool decoded_experiment=argc==3 && std::string_view(argv[2])=="--decoded-experiment";
        if(argc!=2 && !decoded_experiment)throw std::invalid_argument("usage: original_q01_actor_dff_reuse_bench GAME_DATA [--decoded-experiment]");
        const std::filesystem::path game_data(argv[1]);const auto database=ReadOriginalDatabasePackage(game_data);
        std::map<Mode,std::vector<std::uint64_t>> times;std::string expected_report;std::uint64_t expected_digest{};bool baseline_captured=false;std::vector<SceneGob> q01_gobs;
        const std::vector<Mode> modes=decoded_experiment
            ?std::vector<Mode>{Mode::baseline,Mode::raw_bytes,Mode::decoded_actor,Mode::decoded_actor,Mode::raw_bytes,
                Mode::baseline,Mode::raw_bytes,Mode::decoded_actor,Mode::baseline,Mode::decoded_actor,
                Mode::raw_bytes,Mode::baseline,Mode::decoded_actor,Mode::raw_bytes,Mode::baseline}
            :std::vector<Mode>{Mode::baseline,Mode::raw_bytes};
        for(const auto mode:modes){
            auto result=LoadQ01(game_data,database,mode);
            if(!baseline_captured){Check(mode==Mode::baseline,"paired Q01 baseline order changed");expected_report=result.report;expected_digest=result.digest;q01_gobs=result.arena.catalog.gobs;baseline_captured=true;}
            Check(result.report==expected_report&&result.digest==expected_digest,"Q01 original resource report or actor/collision fingerprint changed");
            Check(result.stats.gob_instances==33,"Q01 collision reuse check expected all 33 original GOB instances");
            if(mode==Mode::baseline)Check(result.stats.collision_cpk_reads==33,"Q01 baseline did not perform one original collision DFF read per GOB");
            if(mode==Mode::raw_bytes)Check(result.stats.collision_cpk_reads==0&&result.stats.collision_raw_reuses==33,
                "Q01 production source reuse did not avoid all 33 duplicate collision DFF reads");
            Check(result.stats.cache_bytes<=DecodedActorCache::kByteLimit&&result.stats.cache_entries<=DecodedActorCache::kEntryLimit,"decoded actor cache exceeded its bound");
            if(mode==Mode::decoded_actor){
                CheckIndependentActorCopies(result.arena);
                if(!CheckIndependentPlayback(result.arena,*result.source))
                    std::cout<<"action_state=not-shared cache_contains_only_actor_resources=true reason=no-repeated-Q01-GOB-model-has-embedded-clips\n";
            }
            times[mode].push_back(result.stats.load_us);
            std::cout<<"sample_mode="<<ModeName(mode)<<" load_us="<<result.stats.load_us
                     <<" actor_dff_decodes="<<result.stats.actor_loader_calls<<" actor_dff_bytes="<<result.stats.actor_raw_bytes
                     <<" actor_cache_hits="<<result.stats.cache_hits<<" actor_copy_us="<<result.stats.actor_copy_us<<" cache_insertions="<<result.stats.cache_inserts
                     <<" cache_bytes="<<result.stats.cache_bytes<<" cache_evictions="<<result.stats.cache_evictions
                     <<" collision_cpk_reads="<<result.stats.collision_cpk_reads<<" collision_cpk_bytes="<<result.stats.collision_cpk_bytes
                     <<" collision_raw_reuses="<<result.stats.collision_raw_reuses<<" collision_raw_bytes_reused="<<result.stats.collision_raw_bytes_reused<<" collision_parse_us="<<result.stats.collision_parse_us
                     <<" gob_instances="<<result.stats.gob_instances<<" unique_gob_keys="<<result.stats.unique_keys
                     <<" report_bytes="<<result.report.size()<<" digest="<<std::hex<<result.digest<<std::dec<<'\n';
        }
        CheckCollisionProvenanceFallback(game_data,q01_gobs);
        std::cout<<"median_mode=baseline load_us="<<Median(times[Mode::baseline])<<'\n'
                 <<"median_mode=raw-bytes load_us="<<Median(times[Mode::raw_bytes])<<'\n';
        if(decoded_experiment)std::cout<<"median_mode=decoded-actor load_us="<<Median(times[Mode::decoded_actor])<<'\n';
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
