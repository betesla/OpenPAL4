#pragma once
#include "core/characters/actor.h"
#include <map>
#include <set>
#include <string_view>

namespace pal4::actors {
using portable::Actor;
using portable::Matrix;
using portable::Vertex;
using Vector = std::array<float,3>;

// All names are engine catalog keys, never paths. The caller resolves assets
// in one pinned catalog and owns the animation/rig compatibility contract.
struct Asset {
    std::string rig;
    std::shared_ptr<const Actor> actor;
};
using Catalog = std::map<std::string,Asset>;
struct Outfit {
    struct Model {
        std::shared_ptr<const Actor> body, shadow;
        std::map<std::string,std::shared_ptr<const portable::AnimationClip>> clips;
    };
    struct Frame {
        std::vector<Matrix> pose;
        std::vector<Vertex> body,shadow;
    };
    Frame SampleScene(const std::string& scene,const std::string& action,float seconds) const;
    std::map<std::string,Model> scenes;
    std::map<std::string,std::string> actions;
    std::string package, author, digest, lock;
    std::uint64_t generation{};
};

struct Sample {
    int clip{-1};
    float seconds{}, blend{};
    std::uint64_t revision{};
    bool operator==(const Sample&) const = default;
};
struct Batch {
    std::vector<Matrix> pose;
    std::vector<Vertex> vertices;
    std::vector<Vector> normals;
};
// Each playback owns a separate cache. Callbacks borrow the candidate only;
// a later pass can read an earlier pass but never the original mutable asset.
class Stack {
public:
    using Pose = std::function<void(const Sample&,std::span<Matrix>)>;
    using Skin = std::function<void(const Sample&,std::span<Vertex>,std::span<Vector>)>;
    Stack(const Actor&,std::vector<Pose>,std::vector<Skin>);
    const Batch* Evaluate(Sample,std::span<const Matrix>);
    std::uint64_t Evaluations() const {return evaluations_;}
private:
    const Actor& actor_;
    std::vector<Pose> pose_;
    std::vector<Skin> skin_;
    std::optional<Sample> last_;
    std::optional<Batch> valid_;
    std::uint64_t evaluations_{};
};

struct Selection {
    unsigned leader, trigger, observer;
    bool customCamera;
};
enum class View {explore,story,menu,hit};
struct Route {
    std::string id, target;
    unsigned requiredProgress{};
};
class Journey {
public:
    enum class Event {ready,skip,coldFailure,arrive};
    using Commit = std::function<void(std::string_view,std::string_view)>;
    bool Begin(std::string token, const Route&,unsigned progress,bool eligible,bool testTeleport);
    bool Advance(std::string_view token,Event,const Commit&);
    bool OwnsControl() const {return !active_.empty();}
private:
    bool flying_{};
    std::string active_,target_;
    std::set<std::string> completed_;
};

struct Source {
    std::string package,author,digest,lock,text;
    std::uint64_t generation{};
};
struct RenderPolicy;
class Service {
public:
    explicit Service(Source);
    // An incompatible candidate leaves the previous complete outfit intact.
    bool Bind(const Catalog&,std::span<const std::string> requiredActions);
    std::shared_ptr<const Outfit> Current() const {return outfit_;}
    bool ApplyMaterial(std::string_view model,Actor&) const;
    std::unique_ptr<Stack> Playback(std::string_view model,const Actor&) const;
    RenderPolicy Decorate(std::string_view model,std::string_view action,const Actor&,
                          std::span<Matrix> snapshot) const;
    Selection Select(View,unsigned originalLeader,unsigned trigger,unsigned camera,
                     std::span<const unsigned> legal) const;
    Route Travel() const;
private:
    struct Plan;
    std::shared_ptr<const Plan> plan_;
    std::shared_ptr<const Outfit> outfit_;
};

// Player-scoped lease on the owning thread. No dependency from core to app.
std::shared_ptr<Service> Active();
std::shared_ptr<Service> MountSource(std::optional<Source>);
template<class SignedText>
std::shared_ptr<Service> Mount(const std::optional<SignedText>& text) {
    if (!text) return MountSource({});
    return MountSource(Source{text->package,text->author,text->digest,text->lock,text->text,text->generation});
}
} // namespace pal4::actors
