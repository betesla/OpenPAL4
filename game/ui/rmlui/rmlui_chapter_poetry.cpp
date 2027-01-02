#include "rmlui_chapter_poetry.h"

#include "core/session/game_session.h"
#include "core/session/game_services.h"
#include "core/objects/object_memory.h"
#include "ui/game/poetry.h"
#include "core/scripting/timed_callback_owner.h"
#include "ui/rmlui/views/poetry_view.h"
#include <array>
#include <exception>
#include <stdexcept>
#include <utility>

namespace pal4::sdl_game {

struct RmlChapterPoetry::Impl final : portable::IPoetryPresentation {
    using Callback = std::function<portable::ScriptResponse(const portable::ScriptRequest&)>;

    portable::ChapterHost& host;
    Rml::Context& context;
    std::string assets;
    portable::GameServices& services;
    portable::ObjectMemory memory;
    portable::TimedCallbackOwner timer{memory, memory.Allocate(4u)};
    std::shared_ptr<portable::PoetryView> view;
#ifdef __SWITCH__
    // The two original documents belong to this chapter's UI context. Parse
    // during loading, without presenting, advancing a timer or binding a wait.
    std::array<std::shared_ptr<portable::PoetryView>,2> prepared;
#endif
    portable::PoetryServices poetry{services, *this};
    Callback previous;
    Snapshot snapshot;
    bool closed{};

    static portable::GameServices& RequireServices(portable::ChapterHost& host) {
        if (!host.game_services || !host.game || !host.application_states)
            throw std::invalid_argument("Rml poetry requires active chapter script services");
        return *host.game_services;
    }

    Impl(portable::ChapterHost& chapter, Rml::Context& shared, std::string root)
        : host(chapter), context(shared), assets(std::move(root)), services(RequireServices(chapter)) {
        Callback callback = [this](const portable::ScriptRequest& request) {
            const auto result = poetry.Invoke(request);
            ++snapshot.sequence;
            snapshot.index = std::get<std::int32_t>(request.call.arguments.at(0));
            snapshot.token = result.suspend ? std::optional{request.token} : std::nullopt;
            snapshot.completed = false;
            return result;
        };
#ifdef __SWITCH__
        for (unsigned i=0;i<prepared.size();++i) {
            try {
                auto page=rmlui::CreatePoetryView(context,assets,i);
                page->SetEnabled(page->Snapshot().enabled);
                prepared[i]=std::move(page);
            } catch (const std::runtime_error& e) {
                // A partial UI pack must not block unrelated chapters. The
                // normal script-driven Open still reports missing resources.
                host.trace<<"poetry prepare "<<i<<": "<<e.what()<<'\n';
            }
        }
#endif
        previous.swap(services.poetry);
        services.poetry.swap(callback);
    }

    bool InScene() const {
        return !closed && host.application_states && host.application_states->CurrentStateId() == 1u;
    }

    void Advance(float elapsed) {
        if (!InScene() || !Visible()) return;
        timer.Update(elapsed);
        if (const auto token = poetry.Advance(elapsed)) {
            if (!host.game || !host.game->Complete(*token))
                throw std::logic_error("Rml poetry completion lost its script wait");
            snapshot.completed = true;
            host.trace << "poetry completed context=" << token->context << " sequence=" << token->sequence << std::endl;
        }
    }

    void Detach() {
        if (closed) return;
        if (host.game_services.get() != &services)
            throw std::logic_error("Rml poetry must close before StopGame");
        services.poetry = std::move(previous);
        poetry.Cancel();
        closed = true;
    }

    void Open(std::uint32_t index) override {
        if (view) throw std::logic_error("Rml poetry view already open");
#ifdef __SWITCH__
        if (index<prepared.size() && prepared[index]) {
            view=std::move(prepared[index]);
            return;
        }
#endif
        view = rmlui::CreatePoetryView(context, assets, index);
    }
    void Close() override {
        if (!view) return;
        view->SetPresented(false);
        view.reset();
    }
    void SetVisible(bool value) override { view->SetPresented(value); }
    bool Visible() const override { return view && view->Snapshot().presented; }
    void SetEnabled(bool value) override { view->SetEnabled(value); }
    void SetAlpha(std::uint32_t index, float value) override { view->SetLetterAlpha(index, value); }
    float Alpha(std::uint32_t index) const override { return view->LetterAlpha(index); }
    void ScheduleReset(float delay, std::function<void()> callback) override {
        timer.Schedule("PoetryResume", delay, std::move(callback));
    }
    void CancelReset() override { (void)timer.CancelEvent("PoetryResume"); }
};

RmlChapterPoetry::RmlChapterPoetry(portable::ChapterHost& host, Rml::Context& context, std::string assets)
    : impl_(std::make_unique<Impl>(host, context, std::move(assets))) {}
RmlChapterPoetry::~RmlChapterPoetry() {
    try { Close(); }
    catch (...) { std::terminate(); }
}
void RmlChapterPoetry::Advance(float elapsed) { impl_->Advance(elapsed); }
bool RmlChapterPoetry::Draw(float elapsed) {
    if (!Visible()) return false;
    impl_->view->Draw(elapsed);
    return true;
}
bool RmlChapterPoetry::Visible() const { return impl_->InScene() && impl_->Visible(); }
RmlChapterPoetry::Snapshot RmlChapterPoetry::Observe() const {
    auto snapshot = impl_->snapshot;
    snapshot.visible = Visible();
    if (impl_->view) snapshot.view = impl_->view->Snapshot();
    return snapshot;
}
void RmlChapterPoetry::Close() { impl_->Detach(); }

}
