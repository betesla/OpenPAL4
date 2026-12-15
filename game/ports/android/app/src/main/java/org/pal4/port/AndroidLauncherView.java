package org.pal4.port;

import android.app.AlertDialog;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Build;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.style.RelativeSizeSpan;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Android launcher presentation. The palette and focus treatment follow P4Dev. */
final class AndroidLauncherView extends ScrollView {
    private static final int PANEL = 0xff1e293b;
    private static final int BORDER = 0xff33435b;
    private static final int SELECTED = 0xff213b45;
    private static final int TEXT = 0xfff0f5fb;
    private static final int MUTED = 0xffadbace;
    private final int accent;

    final Button play, check, importData, uploadCrash;
    final TextView version, status, crashStatus;
    final ProgressBar progress;

    AndroidLauncherView(Context context, Runnable onPlay, Runnable onCheck,
                        Runnable onSettings, Runnable onImport, Runnable onUpload) {
        super(context);
        accent = context.getColor(R.color.pal4_launcher_accent);
        setBackgroundColor(context.getColor(R.color.pal4_launcher_background));
        setFillViewport(true);
        setOnApplyWindowInsetsListener((view, insets) -> {
            if (Build.VERSION.SDK_INT >= 28 && insets.getDisplayCutout() != null) {
                android.view.DisplayCutout cutout = insets.getDisplayCutout();
                setPadding(cutout.getSafeInsetLeft(), cutout.getSafeInsetTop(),
                    cutout.getSafeInsetRight(), cutout.getSafeInsetBottom());
            } else {
                setPadding(0, 0, 0, 0);
            }
            return insets;
        });

        LinearLayout content = column();
        content.setPadding(dp(26), dp(18), dp(26), dp(18));
        addView(content, new LayoutParams(MATCH_PARENT, WRAP_CONTENT));

        LinearLayout heading = new LinearLayout(context);
        heading.setGravity(Gravity.CENTER_VERTICAL);
        LinearLayout name = column();
        TextView title = label("仙剑奇侠传四", 28, TEXT);
        title.setTypeface(Typeface.DEFAULT, Typeface.BOLD);
        name.addView(title);
        name.addView(label("VULKAN", 12, accent));
        heading.addView(name, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        version = label("", 14, MUTED);
        version.setGravity(Gravity.END);
        heading.addView(version, new LinearLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT));
        append(content, heading, 0);

        play = action("启动游戏", "进入游戏主菜单", onPlay);
        check = action("检查更新", "检查并安装新版程序", onCheck);
        Button settings = action("设置", "帧率、抗锯齿与调试", onSettings);
        importData = action("导入游戏数据", "从本机选择 .pal4data", onImport);
        append(content, pair(play, check), 14);
        append(content, pair(settings, importData), 8);

        LinearLayout feedback = column();
        feedback.setBackground(panel(PANEL, BORDER, 1));
        feedback.setPadding(dp(14), dp(8), dp(14), dp(8));
        status = label("", 14, TEXT);
        status.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        feedback.addView(status);
        progress = new ProgressBar(context, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(100);
        progress.setProgressTintList(ColorStateList.valueOf(accent));
        progress.setIndeterminateTintList(ColorStateList.valueOf(accent));
        append(feedback, progress, 4);
        append(content, feedback, 12);

        crashStatus = label("", 14, MUTED);
        crashStatus.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        append(content, crashStatus, 8);
        uploadCrash = action("上传崩溃报告", "", onUpload);
        append(content, uploadCrash, 8);
    }

    static void enterFullscreen(Window window) {
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams attributes = window.getAttributes();
            attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(attributes);
        }
        if (Build.VERSION.SDK_INT >= 30) window.setDecorFitsSystemWindows(false);
        hideSystemBars(window);
    }

    @SuppressWarnings("deprecation")
    static void hideSystemBars(Window window) {
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = window.getDecorView().getWindowInsetsController();
            if (controller != null) {
                controller.setSystemBarsBehavior(
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
                controller.hide(WindowInsets.Type.systemBars());
            }
        } else {
            window.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY |
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION |
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
        }
    }

    interface SaveDisplaySettings {
        void save(boolean fps, boolean debug, int samples);
    }

    void showDisplaySettings(boolean showFps, boolean debugMenu, int samples, int mask, SaveDisplaySettings save) {
        Context context = getContext();
        ScrollView scroll = new ScrollView(context);
        LinearLayout content = column();
        content.setPadding(dp(22), dp(4), dp(22), dp(8));
        scroll.addView(content, new LayoutParams(MATCH_PARENT, WRAP_CONTENT));
        CheckBox fps = new CheckBox(context);
        fps.setText("显示帧率（FPS）");
        fps.setChecked(showFps);
        fps.setMinHeight(dp(48));
        append(content, fps, 0);
        CheckBox debug = new CheckBox(context);
        debug.setText("在悬浮箭头中启用调试功能");
        debug.setChecked(debugMenu);
        debug.setMinHeight(dp(48));
        append(content, debug, 0);
        append(content, label("场景抗锯齿（MSAA）", 16, TEXT), 8);
        RadioGroup choices = new RadioGroup(context);
        choices.setOrientation(RadioGroup.HORIZONTAL);
        for (int count : new int[]{0, 2, 4}) {
            RadioButton option = new RadioButton(context);
            option.setId(View.generateViewId());
            option.setText(count == 0 ? "关闭" : count + "×");
            option.setEnabled(SceneSamples.supported(mask, count));
            option.setMinHeight(dp(48));
            option.setTag(count);
            choices.addView(option, new RadioGroup.LayoutParams(0, WRAP_CONTENT, 1));
            if (samples == count) choices.check(option.getId());
        }
        append(content, choices, 0);
        String hint = mask == 0 ? "当前设备不支持 2× 或 4× 抗锯齿。"
            : "下次启动游戏时生效。倍数越高，耗电越多；若帧率下降，请降低倍数或关闭。";
        if (mask == SceneSamples.UNKNOWN) hint += "首次启动时将根据设备支持情况调整。";
        append(content, label(hint, 14, MUTED), 2);
        new AlertDialog.Builder(context).setTitle("设置").setView(scroll)
            .setNegativeButton("取消", null)
            .setPositiveButton("确定", (dialog, which) -> {
                View selected = choices.findViewById(choices.getCheckedRadioButtonId());
                save.save(fps.isChecked(), debug.isChecked(), (Integer)selected.getTag());
            }).show();
    }

    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(getContext());
        layout.setOrientation(LinearLayout.VERTICAL);
        return layout;
    }

    private TextView label(String text, int size, int color) {
        TextView view = new TextView(getContext());
        view.setText(text);
        view.setTextSize(size);
        view.setTextColor(color);
        return view;
    }

    private void append(LinearLayout layout, View view, int gap) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT);
        params.topMargin = dp(gap);
        layout.addView(view, params);
    }

    private LinearLayout pair(Button left, Button right) {
        LinearLayout row = new LinearLayout(getContext());
        LinearLayout.LayoutParams leftParams = new LinearLayout.LayoutParams(0, MATCH_PARENT, 1);
        leftParams.setMarginEnd(dp(10));
        row.addView(left, leftParams);
        row.addView(right, new LinearLayout.LayoutParams(0, MATCH_PARENT, 1));
        return row;
    }

    private Button action(String title, String subtitle, Runnable click) {
        Button button = new Button(getContext());
        button.setAllCaps(false);
        button.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        button.setTextSize(17);
        button.setMinHeight(dp(60));
        button.setPadding(dp(14), dp(8), dp(14), dp(8));
        SpannableString text = new SpannableString(subtitle.isEmpty() ? title : title + "\n" + subtitle);
        if (!subtitle.isEmpty()) {
            text.setSpan(new RelativeSizeSpan(0.77f), title.length() + 1, text.length(),
                Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
        button.setText(text);
        int[] disabled = {-android.R.attr.state_enabled};
        int[] focused = {android.R.attr.state_focused};
        int[] normal = {};
        button.setTextColor(new ColorStateList(new int[][]{disabled, focused, normal},
            new int[]{MUTED, accent, TEXT}));
        StateListDrawable states = new StateListDrawable();
        states.addState(disabled, panel(0xff172131, BORDER, 1));
        states.addState(focused, panel(SELECTED, accent, 2));
        states.addState(normal, panel(PANEL, BORDER, 1));
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x3066e4cb), states, null));
        button.setStateListAnimator(null);
        button.setOnClickListener(view -> click.run());
        return button;
    }

    private GradientDrawable panel(int fill, int edge, int stroke) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill);
        drawable.setCornerRadius(dp(12));
        drawable.setStroke(dp(stroke), edge);
        return drawable;
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }
}
