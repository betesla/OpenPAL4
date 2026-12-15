#include "core/combat/combat_camera_provider.h"
#include "../../app/combat/combat_pointer_geometry.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace pal4::portable;

namespace {
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

bool Near(float a, float b) { return std::abs(a - b) < 0.002f; }

float MaxError(const std::array<float, 3>& actual,
               const std::array<float, 3>& expected) {
    float error{};
    for (unsigned i = 0; i < 3; ++i)
        error = std::max(error, std::abs(actual[i] - expected[i]));
    return error;
}

std::array<float, 2> ProjectScreen(const std::array<float, 16>& matrix,
                                  const std::array<float, 3>& point) {
    std::array<float, 4> clip{};
    for (unsigned row = 0; row < 4; ++row)
        clip[row] = matrix[row] * point[0] + matrix[4 + row] * point[1] +
                    matrix[8 + row] * point[2] + matrix[12 + row];
    return {clip[0] / clip[3] * 0.5f + 0.5f,
            0.5f - clip[1] / clip[3] * 0.5f};
}

void Reject(auto&& action) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    Check(rejected, "invalid CombatCamera operation was accepted");
}

void NamedSetupAndCurrent() {
    GameCameraSystem cameras;
    CombatCameraProvider combat(cameras);
    const auto main_pose = cameras.Pose();
    const auto main_matrix = cameras.Matrix(4.0f / 3.0f);

    Check(combat.Current() == CombatCameraProvider::kCameraToken,
          "CombatCamera name must resolve to the initialized camera token");
    Check(combat.Setup() == CombatCameraProvider::kCameraToken,
          "shared CombatCamera setup must return its logical camera token");
    const auto unchanged_main = cameras.Pose();
    Check(unchanged_main.eye == main_pose.eye &&
              unchanged_main.target == main_pose.target &&
              cameras.Matrix(4.0f / 3.0f) == main_matrix,
          "named setup must not replace or mutate MainCamera");

    const auto activation = combat.Activate();
    Check(combat.Active(), "CombatCamera activation must be visible in scope");
    const auto pose = combat.Pose();
    Check(pose.target == std::array<float, 3>{13.0f, 20.0f, -2.0f} &&
              Near(pose.requested_distance, 452.0f) &&
              Near(pose.angles[0], 178.0f) && Near(pose.angles[1], 14.0f) &&
              Near(pose.angles[2], 0.0f),
          "shared setup order must install the recovered combat pose");

    const auto sdk_eye = std::array<float, 3>{-2.305980682f, 129.3486938f,
                                               436.3065186f};
    const auto sdk_right = std::array<float, 3>{-0.9993908405f, 0.0f,
                                                 -0.03489945084f};
    const auto sdk_up = std::array<float, 3>{0.008442941122f, 0.9702957273f,
                                              -0.2417745292f};
    const auto sdk_forward = std::array<float, 3>{0.03386278823f,
                                                   -0.2419219017f,
                                                   -0.9697046876f};
    Check(MaxError(pose.eye, sdk_eye) < 0.00001f &&
              MaxError(pose.right, sdk_right) < 0.000001f &&
              MaxError(pose.up, sdk_up) < 0.000001f &&
              MaxError(pose.forward, sdk_forward) < 0.000001f &&
              std::abs(pose.target[1] - 19.99999237f) < 0.00001f,
          "portable CombatCamera getters diverged from the captured SDK pose");

    const auto render_pose = combat.RenderPose(4.0f / 3.0f);
    Check(render_pose.eye == pose.eye && render_pose.nearPlane == 5.0f &&
              render_pose.farPlane == 44700.0f &&
              Near(render_pose.viewWindow[0], 0.5f) &&
              Near(render_pose.viewWindow[1], 0.375f),
          "backend render pose must use slot 2 and configured projection");
    const auto matrix = combat.Matrix(4.0f / 3.0f);
    Check(matrix == cameras.Matrix(4.0f / 3.0f, 2),
          "provider matrix must be the shared GameCameraSystem matrix");
    const auto sdk_view_projection = std::array<float, 16>{
        1.998781681f, 0.0225145109f, 0.03387036175f, 0.03386278823f,
        0.0f, 2.587455273f, -0.2419760078f, -0.2419219017f,
        0.06979890168f, -0.6447321177f, -0.9699215293f, -0.9697046876f,
        -25.84456444f, -53.33123779f, 444.5593262f, 454.4588318f};
    float matrix_error{};
    for (unsigned i = 0; i < 16; ++i)
        matrix_error = std::max(matrix_error,
                                std::abs(matrix[i] - sdk_view_projection[i]));
    Check(matrix_error <= 6.103515625e-5f,
          "portable VP exceeded the SDK capture's maximum element error");
    const std::array<std::array<float, 3>, 6> sdk_points{{
        {16.38627815f, -4.19219017f, -98.97046661f},
        {6.392370224f, -4.19219017f, -99.31945801f},
        {26.38018608f, -4.19219017f, -98.62147522f},
        {16.47070694f, 5.510766983f, -101.3882141f},
        {16.30184937f, -13.89514732f, -96.55271912f},
        {9.763334274f, 6.468022346f, -81.23641968f}}};
    const std::array<std::array<float, 2>, 6> sdk_screens{{
        {0.5f, 0.4999999702f}, {0.4818840623f, 0.4999999702f},
        {0.5181159377f, 0.4999999702f}, {0.5f, 0.4758453965f},
        {0.5f, 0.5241545439f}, {0.4887217879f, 0.484962374f}}};
    float screen_error{};
    for (unsigned i = 0; i < sdk_points.size(); ++i) {
        const auto projected = ProjectScreen(matrix, sdk_points[i]);
        screen_error = std::max(screen_error,
                                std::abs(projected[0] - sdk_screens[i][0]));
        screen_error = std::max(screen_error,
                                std::abs(projected[1] - sdk_screens[i][1]));
    }
    Check(screen_error <= 0.0000001f,
          "portable normalized projection diverged from captured SDK points");

    Scene empty;
    combat.Update(0.0f, empty);
    Check(cameras.Pose().eye == main_pose.eye &&
              cameras.Matrix(4.0f / 3.0f) == main_matrix,
          "combat update must leave MainCamera state unchanged");
    {
        auto nested = combat.Activate();
        Check(combat.Active(), "nested activation must remain active");
    }
    Check(combat.Active(), "nested activation must restore enclosing scope");
    Reject([&] { static_cast<void>(combat.Setup()); });
    static_cast<void>(activation);
}

void ActivationRestoresAndGuardsAccess() {
    GameCameraSystem cameras;
    CombatCameraProvider combat(cameras);
    static_cast<void>(combat.Setup());
    Check(!combat.Active(), "provider must start inactive");
    Reject([&] { static_cast<void>(combat.RenderPose(1.0f)); });
    {
        auto activation = combat.Activate();
        Check(combat.Active(), "activation must set scoped state");
        Reject([&] { combat.Update(-1.0f, Scene{}); });
        static_cast<void>(activation);
    }
    Check(!combat.Active(), "activation destructor must restore inactive state");
    Check(cameras.Pose().target == std::array<float, 3>{},
          "restoration must preserve MainCamera ownership and pose");
}

void QuickSelectionReachesRenderCamera() {
    GameCameraSystem cameras;
    cameras.SetCollision(false);
    cameras.SetParameters(0, {100, 30, -40}, {225, 25, 0}, 300);
    CombatCameraProvider combat(cameras);
    (void)combat.Setup();
    const auto normal = cameras.Matrix(4.f / 3.f, 2);
    combat.SelectCamera(true);
    Check(combat.SelectedCamera() == CombatCameraProvider::kMainCameraToken &&
          combat.Current() == CombatCameraProvider::kCameraToken,
          "selected render camera must remain distinct from named CombatCamera");
    {
        auto activation = combat.Activate();
        Check(combat.Matrix(4.f / 3.f) == cameras.Matrix(4.f / 3.f, 0) &&
              combat.RenderPose(4.f / 3.f).eye == cameras.RenderPose(4.f / 3.f, 0).eye,
              "quick selection did not reach actual render pose and matrix");
        Reject([&] { combat.SelectCamera(false); });
        combat.Update(.016f, Scene{});
        Check(cameras.Matrix(4.f / 3.f, 2) == normal,
              "quick frame updated the inactive CombatCamera");
        static_cast<void>(activation);
    }
    combat.SelectCamera(false);
    auto activation = combat.Activate();
    Check(combat.SelectedCamera() == CombatCameraProvider::kCameraToken &&
          combat.Matrix(4.f / 3.f) == normal,
          "normal selection did not restore CombatCamera rendering");
    static_cast<void>(activation);
}
void WidescreenKeepsAuthoredVerticalFraming() {
    constexpr float authored = 4.0f / 3.0f;
    GameCameraSystem cameras;
    cameras.SetCollision(false);
    cameras.SetParameters(0, {100, 30, -40}, {225, 25, 0}, 300);
    CombatCameraProvider combat(cameras);
    (void)combat.Setup();
    for (const bool quick : {false, true}) {
        combat.SelectCamera(quick);
        const auto activation = combat.Activate();
        const auto original = combat.RenderPose(authored);
        const auto original_matrix = combat.Matrix(authored);
        const int slot = quick ? 0 : 2;
        Check(original.viewWindow == cameras.RenderPose(authored, slot).viewWindow &&
                  original_matrix == cameras.Matrix(authored, slot),
              "authored 4:3 battle projection must remain exactly unchanged");
        std::array<float, 3> point{};
        for (int i = 0; i != 3; ++i)
            point[i] = original.eye[i] + 100.0f * original.at[i] +
                       35.0f * original.up[i] - 33.0f * original.right[i];
        const auto original_screen = ProjectScreen(original_matrix, point);
        const auto original_ray = pal4::sdl_game::CombatPointerGeometry::MakeRay(original, original_screen);
        Check(original_screen[1] > 0.0f && original_screen[1] < 0.05f,
              "battle test point must be visible near the 4:3 top edge");
        Check(ProjectScreen(cameras.Matrix(16.f / 9.f, slot), point)[1] < 0.0f,
              "legacy 16:9 fit must crop the regression point");
        for (const float aspect : {16.f / 9.f, 20.f / 9.f, 21.f / 9.f}) {
            const auto wide = combat.RenderPose(aspect);
            const auto screen = ProjectScreen(combat.Matrix(aspect), point);
            Check(wide.viewWindow[1] == original.viewWindow[1] &&
                      Near(wide.viewWindow[0], wide.viewWindow[1] * aspect) &&
                      wide.viewWindow[0] > original.viewWindow[0] &&
                      wide.eye == original.eye && wide.up == original.up &&
                      Near(screen[1], original_screen[1]) &&
                      Near(screen[0] - 0.5f, (original_screen[0] - 0.5f) * authored / aspect),
                  "battle camera must keep top-edge framing and reveal only more horizontally");
            const auto ray = pal4::sdl_game::CombatPointerGeometry::MakeRay(wide, screen);
            Check(MaxError(ray.ray_start, original_ray.ray_start) < 0.0001f,
                  "wide frame must pick the same world point at the projected pointer");
        }
        Check(combat.Matrix(1.f) == cameras.Matrix(1.f, slot),
              "non-wide battle projection must remain unchanged");
    }
}
}  // namespace

int main() {
    try {
        NamedSetupAndCurrent();
        ActivationRestoresAndGuardsAccess();
        QuickSelectionReachesRenderCamera();
        WidescreenKeepsAuthoredVerticalFraming();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "named CombatCamera provider and scoped activation passed\n";
}
