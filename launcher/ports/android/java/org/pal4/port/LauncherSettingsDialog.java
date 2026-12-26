package org.pal4.port;

import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Build;
import android.view.ContextThemeWrapper;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.Menu;
import android.view.View;
import android.view.Window;
import android.widget.CheckBox;
import android.widget.CompoundButton;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.PopupMenu;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

import java.util.function.IntPredicate;
import java.util.function.IntSupplier;
import java.util.function.Supplier;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Keep the same controls and scroll positions when the navigation rail becomes a tab strip. */
final class LauncherSettingsDialog extends Dialog {
    static final int GRAPHICS = 0, INPUT = 1, DEBUG = 2;
    private static final String[] SECTIONS = {"画面", "操作", "调试"};
    private final AndroidLauncherView host;
    private final LinearLayout body, navigation;
    private final FrameLayout pages;
    private final LinearLayout[] groups = new LinearLayout[SECTIONS.length];
    private final TextView[] tabs = new TextView[SECTIONS.length];
    private final TextView save;
    private final TextView note;
    private int current;
    private boolean light;
    private PopupMenu popup;

    LauncherSettingsDialog(AndroidLauncherView host, boolean light) {
        super(host.getContext(), light ? android.R.style.Theme_Material_Light_NoActionBar_Fullscreen
            : android.R.style.Theme_Material_NoActionBar_Fullscreen);
        this.host = host;
        this.light = light;
        Window window = getWindow();
        AndroidLauncherView.enterFullscreen(window);
        window.setLayout(MATCH_PARENT, MATCH_PARENT);
        FrameLayout root = new FrameLayout(getContext());
        host.bindPalette(root, () -> root.setBackgroundColor(lightMode(0xfff5f3ef, 0xff1a1a1d)));
        LinearLayout shell = box(false);
        root.addView(shell, new FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT, Gravity.CENTER_HORIZONTAL));
        if (Build.VERSION.SDK_INT >= 28) {
            root.setOnApplyWindowInsetsListener((view, insets) -> {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout == null) view.setPadding(0, 0, 0, 0);
                else view.setPadding(cutout.getSafeInsetLeft(), cutout.getSafeInsetTop(),
                    cutout.getSafeInsetRight(), cutout.getSafeInsetBottom());
                return insets;
            });
        }
        LinearLayout header = box(true);
        shell.addView(header, MATCH_PARENT, WRAP_CONTENT);
        TextView title = label("游戏设置", 21, false);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        TextView cancel = label("取消", 15, false);
        cancel.setGravity(Gravity.CENTER);
        cancel.setOnClickListener(v -> cancel());
        host.bindPalette(cancel, () -> {
            cancel.setTextColor(foreground());
            cancel.setBackground(actionBackground(tile()));
        });
        header.addView(cancel, dp(68), dp(44));
        save = label("保存", 15, false);
        save.setGravity(Gravity.CENTER);
        save.setTypeface(Typeface.DEFAULT_BOLD);
        host.bindPalette(save, () -> {
            save.setTextColor(lightMode(0xffffffff, 0xff29272d));
            save.setBackground(actionBackground(gold()));
        });
        LinearLayout.LayoutParams saveParams = new LinearLayout.LayoutParams(dp(76), dp(44));
        saveParams.leftMargin = dp(8);
        header.addView(save, saveParams);
        body = box(false);
        shell.addView(body, new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1));
        navigation = box(true);
        body.addView(navigation);
        pages = new FrameLayout(getContext());
        body.addView(pages);
        for (int i = 0; i < SECTIONS.length; i++) {
            int index = i;
            TextView tab = label(SECTIONS[i], 16, false);
            tabs[i] = tab;
            tab.setGravity(Gravity.CENTER);
            tab.setOnClickListener(v -> select(index));
            host.bindPalette(tab, () -> styleTab(index));
            navigation.addView(tab);
            ScrollView scroll = new ScrollView(getContext());
            scroll.setVerticalScrollBarEnabled(false);
            groups[i] = box(false);
            scroll.addView(groups[i], MATCH_PARENT, WRAP_CONTENT);
            pages.addView(scroll, MATCH_PARENT, MATCH_PARENT);
        }
        note = label("保存后，下次启动游戏时生效。", 13, true);
        note.setPadding(dp(4), dp(8), 0, 0);
        shell.addView(note, MATCH_PARENT, WRAP_CONTENT);
        select(GRAPHICS);
        shell.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (r-l == or-ol && b-t == ob-ot) return;
            if (popup != null) popup.dismiss();
            boolean wide = r-l >= dp(540) && r-l > b-t;
            int sides = Math.max(dp(14), (r-l - dp(920))/2);
            shell.setPadding(sides, dp(10), sides, dp(10));
            body.setPadding(0, dp(10), 0, 0);
            body.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
            navigation.setOrientation(wide ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
            navigation.setLayoutParams(new LinearLayout.LayoutParams(
                wide ? dp(122) : MATCH_PARENT, wide ? MATCH_PARENT : WRAP_CONTENT));
            navigation.setPadding(0, 0, wide ? dp(12) : 0, wide ? 0 : dp(10));
            pages.setLayoutParams(new LinearLayout.LayoutParams(wide ? 0 : MATCH_PARENT, wide ? MATCH_PARENT : 0, 1));
            for (int i = 0; i < tabs.length; i++) {
                LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    wide ? MATCH_PARENT : 0, dp(46), wide ? 0 : 1);
                if (wide) params.bottomMargin = dp(6);
                else if (i > 0) params.leftMargin = dp(6);
                tabs[i].setLayoutParams(params);
            }
            note.setVisibility(b-t >= dp(330) ? View.VISIBLE : View.GONE);
        });
        setContentView(root);
    }

    void setLight(boolean light) { this.light = light; }
    private int lightMode(int day, int night) { return light ? day : night; }
    private int foreground() { return lightMode(0xff29272d, 0xfff3f1ee); }
    private int muted() { return lightMode(0xff69656a, 0xffb4b2b8); }
    private int gold() { return lightMode(0xff795722, 0xffe9ce9c); }
    private int tile() { return lightMode(0xffe8e4df, 0xff353438); }
    private int dp(int n) { return host.dp(n); }

    private RippleDrawable actionBackground(int color) {
        GradientDrawable shape = host.panel(color, 0, 0);
        return new RippleDrawable(ColorStateList.valueOf(0x38e9ce9c), shape, null);
    }

    private LinearLayout box(boolean row) {
        LinearLayout layout = new LinearLayout(getContext());
        layout.setOrientation(row ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        layout.setGravity(row ? Gravity.CENTER_VERTICAL : Gravity.TOP);
        return layout;
    }

    private TextView label(String value, int sp, boolean secondary) {
        TextView text = new TextView(getContext());
        text.setText(value);
        text.setTextSize(sp);
        text.setIncludeFontPadding(false);
        host.bindPalette(text, () -> text.setTextColor(secondary ? muted() : foreground()));
        return text;
    }

    private void styleTab(int index) {
        TextView tab = tabs[index];
        boolean active = index == current;
        tab.setSelected(active);
        tab.setTypeface(active ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        tab.setTextColor(active ? gold() : muted());
        tab.setBackground(actionBackground(active ? lightMode(0xfff0e1c5, 0xff4a4033) : tile()));
    }

    private void select(int index) {
        current = index;
        for (int i = 0; i < tabs.length; i++) {
            styleTab(i);
            pages.getChildAt(i).setVisibility(i == current ? View.VISIBLE : View.GONE);
        }
    }

    private void row(int section, String title, String detail, View control, Runnable onClick) {
        LinearLayout line = box(true);
        line.setMinimumHeight(dp(56));
        line.setPadding(dp(15), dp(10), dp(13), dp(10));
        host.bindPalette(line, () -> line.setBackground(new RippleDrawable(ColorStateList.valueOf(0x28e9ce9c),
            host.panel(lightMode(0xffffffff, 0xff202024), lightMode(0xffdfdad3, 0xff4a494d), 1), null)));
        LinearLayout copy = box(false);
        copy.setPadding(0, 0, dp(10), 0);
        copy.addView(label(title, 16, false), MATCH_PARENT, WRAP_CONTENT);
        if (!detail.isEmpty()) {
            TextView hint = label(detail, 13, true);
            hint.setPadding(0, dp(4), 0, 0);
            copy.addView(hint, MATCH_PARENT, WRAP_CONTENT);
        }
        line.addView(copy, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        line.addView(control, WRAP_CONTENT, WRAP_CONTENT);
        line.setOnClickListener(v -> onClick.run());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT);
        params.bottomMargin = dp(8);
        groups[section].addView(line, params);
    }

    CompoundButton toggle(int section, String title, String detail, boolean checked) {
        Switch toggle = new Switch(getContext());
        toggle.setContentDescription(title);
        toggle.setChecked(checked);
        toggle.setSwitchMinWidth(dp(44));
        int[][] states = {{android.R.attr.state_checked}, {}};
        host.bindPalette(toggle, () -> {
            toggle.setThumbTintList(new ColorStateList(states, new int[]{gold(), muted()}));
            toggle.setTrackTintList(new ColorStateList(states,
                new int[]{lightMode(0xffdfbf85, 0xff796445), tile()}));
        });
        row(section, title, detail, toggle, toggle::performClick);
        return toggle;
    }

    Supplier<AndroidGameSettings.Tilt> tiltControls(AndroidGameSettings.Tilt initial) {
        CompoundButton toggle = toggle(INPUT, "陀螺仪切换战斗目标",
            "左右倾斜切换一次，回正保留当前目标。仍需手动确认。", initial.enabled);
        LinearLayout card = box(false);
        card.setPadding(dp(15), dp(10), dp(15), dp(4));
        LinearLayout heading = box(true);
        heading.addView(label("倾斜灵敏度", 16, false), new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        TextView angle = label("", 15, false);
        heading.addView(angle, WRAP_CONTENT, WRAP_CONTENT);
        card.addView(heading, MATCH_PARENT, WRAP_CONTENT);

        LinearLayout track = box(true);
        SeekBar bar = new SeekBar(getContext());
        bar.setMax(CombatTiltGesture.MAX_DEGREES - CombatTiltGesture.MIN_DEGREES);
        bar.setKeyProgressIncrement(1);
        bar.setProgress(CombatTiltGesture.MAX_DEGREES - initial.degrees);
        IntSupplier selected = () -> CombatTiltGesture.MAX_DEGREES - bar.getProgress();
        Runnable refresh = () -> {
            String text = "触发角度 " + selected.getAsInt() + "°";
            angle.setText(text);
            bar.setContentDescription("倾斜灵敏度，" + text);
        };
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar view, int progress, boolean user) { refresh.run(); }
            @Override public void onStartTrackingTouch(SeekBar view) {}
            @Override public void onStopTrackingTouch(SeekBar view) {}
        });
        refresh.run();
        track.addView(label("低", 13, true));
        track.addView(bar, new LinearLayout.LayoutParams(0, dp(48), 1));
        track.addView(label("高", 13, true));
        card.addView(track, MATCH_PARENT, WRAP_CONTENT);
        CheckBox reverse = new CheckBox(getContext());
        reverse.setText("反转左右");
        reverse.setTextSize(15);
        reverse.setChecked(initial.reversed);
        reverse.setMinHeight(dp(48));
        card.addView(reverse, MATCH_PARENT, WRAP_CONTENT);
        host.bindPalette(card, () -> {
            reverse.setTextColor(foreground());
            reverse.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}},
                new int[]{gold(), muted()}));
            card.setBackground(host.panel(lightMode(0xffffffff, 0xff202024), lightMode(0xffdfdad3, 0xff4a494d), 1));
            angle.setTextColor(gold());
            bar.setThumbTintList(ColorStateList.valueOf(gold()));
            bar.setProgressTintList(ColorStateList.valueOf(gold()));
            bar.setProgressBackgroundTintList(ColorStateList.valueOf(lightMode(0xffd5cfc6, 0xff565459)));
        });
        Runnable enable = () -> {
            bar.setEnabled(toggle.isChecked());
            reverse.setEnabled(toggle.isChecked());
            card.setAlpha(toggle.isChecked() ? 1f : .5f);
        };
        toggle.setOnCheckedChangeListener((button, checked) -> enable.run());
        enable.run();
        groups[INPUT].addView(card, MATCH_PARENT, WRAP_CONTENT);
        return () -> new AndroidGameSettings.Tilt(toggle.isChecked(), selected.getAsInt(), reverse.isChecked());
    }

    private TextView valueLabel(String value) {
        TextView text = label(value, 14, false);
        text.setGravity(Gravity.CENTER);
        text.setMinWidth(dp(82));
        text.setPadding(dp(10), dp(8), dp(10), dp(8));
        host.bindPalette(text, () -> {
            text.setTextColor(gold());
            text.setBackground(host.panel(lightMode(0xfff7efdf, 0xff39332d), 0, 0));
        });
        return text;
    }

    void link(int section, String title, String detail, Runnable action) {
        row(section, title, detail, valueLabel("编辑  ›"), action);
    }

    IntSupplier choice(int section, String title, String detail, String[] values,
                       int initial, IntPredicate supported) {
        TextView value = valueLabel(values[initial] + "  ▾");
        value.setTag(initial);
        row(section, title, detail, value, () -> {
            ContextThemeWrapper theme = new ContextThemeWrapper(getContext(),
                light ? android.R.style.Theme_Material_Light : android.R.style.Theme_Material);
            popup = new PopupMenu(theme, value, Gravity.END);
            Menu options = popup.getMenu();
            for (int i = 0; i < values.length; ++i)
                options.add(1, i + 1, i, values[i]).setEnabled(supported.test(i));
            options.setGroupCheckable(1, true, true);
            options.getItem((Integer)value.getTag()).setChecked(true);
            popup.setOnMenuItemClickListener(item -> {
                int index = item.getItemId() - 1;
                value.setTag(index);
                value.setText(values[index] + "  ▾");
                return true;
            });
            popup.setOnDismissListener(menu -> popup = null);
            popup.show();
        });
        return () -> (Integer)value.getTag();
    }

    void onSave(Runnable action) {
        save.setOnClickListener(v -> { action.run(); dismiss(); });
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) AndroidLauncherView.hideSystemBars(getWindow());
    }

    @Override protected void onStop() {
        if (popup != null) popup.dismiss();
        super.onStop();
    }
}
