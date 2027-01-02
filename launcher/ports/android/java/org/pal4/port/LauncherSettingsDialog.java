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

import java.util.HashMap;
import java.util.function.IntPredicate;
import java.util.function.IntSupplier;
import java.util.function.Supplier;

import static org.pal4.port.LauncherSettings.*;
import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Keep the same controls and scroll positions when the navigation rail becomes a tab strip. */
final class LauncherSettingsDialog extends Dialog {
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
        host.bindPalette(root, () -> root.setBackgroundColor(host.palette().BACKGROUND));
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
        TextView title = label(TITLE, 21, false);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        header.addView(title, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        TextView cancel = label(CANCEL, 15, false);
        cancel.setGravity(Gravity.CENTER);
        cancel.setOnClickListener(v -> cancel());
        host.bindPalette(cancel, () -> {
            cancel.setTextColor(foreground());
            cancel.setBackground(actionBackground(tile()));
        });
        header.addView(cancel, dp(68), dp(44));
        save = label(SAVE, 15, false);
        save.setGravity(Gravity.CENTER);
        save.setTypeface(Typeface.DEFAULT_BOLD);
        host.bindPalette(save, () -> {
            save.setTextColor(host.palette().ON_PRIMARY);
            save.setBackground(actionBackground(host.palette().PRIMARY));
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
        note = label(NOTE, 13, true);
        note.setPadding(dp(4), dp(8), 0, 0);
        shell.addView(note, MATCH_PARENT, WRAP_CONTENT);
        select(0);
        shell.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            if (r-l == or-ol && b-t == ob-ot) return;
            if (popup != null) popup.dismiss();
            boolean wide = r-l >= dp(WIDE_AT) && r-l > b-t;
            int sides = Math.max(dp(14), (r-l - dp(PAGE_WIDTH))/2);
            shell.setPadding(sides, dp(10), sides, dp(10));
            body.setPadding(0, dp(10), 0, 0);
            body.setOrientation(wide ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
            navigation.setOrientation(wide ? LinearLayout.VERTICAL : LinearLayout.HORIZONTAL);
            navigation.setLayoutParams(new LinearLayout.LayoutParams(
                wide ? dp(RAIL_WIDTH) : MATCH_PARENT, wide ? MATCH_PARENT : WRAP_CONTENT));
            navigation.setPadding(0, 0, wide ? dp(12) : 0, wide ? 0 : dp(10));
            pages.setLayoutParams(new LinearLayout.LayoutParams(wide ? 0 : MATCH_PARENT, wide ? MATCH_PARENT : 0, 1));
            for (int i = 0; i < tabs.length; i++) {
                LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                    wide ? MATCH_PARENT : 0, dp(TAB_HEIGHT), wide ? 0 : 1);
                if (wide) params.bottomMargin = dp(6);
                else if (i > 0) params.leftMargin = dp(6);
                tabs[i].setLayoutParams(params);
            }
            note.setVisibility(b-t >= dp(NOTE_AT) ? View.VISIBLE : View.GONE);
        });
        setContentView(root);
    }

    void setLight(boolean light) { this.light = light; }
    private int foreground() { return host.palette().TEXT; }
    private int muted() { return host.palette().MUTED; }
    private int gold() { return host.palette().ACCENT; }
    private int tile() { return host.palette().PANEL; }
    private int accentTint(int alpha) { return (gold() & 0xffffff) | (alpha << 24); }
    private int dp(int n) { return host.dp(n); }

    private RippleDrawable actionBackground(int color) {
        GradientDrawable shape = host.panel(color, 0, 0);
        return new RippleDrawable(ColorStateList.valueOf(accentTint(0x38)), shape, null);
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
        tab.setTextColor(active ? host.palette().ON_PRIMARY : muted());
        tab.setBackground(actionBackground(active ? host.palette().PRIMARY : tile()));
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
        host.bindPalette(line, () -> line.setBackground(new RippleDrawable(ColorStateList.valueOf(accentTint(0x28)),
            host.panel(tile(), host.palette().BORDER, 1), null)));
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

    private CompoundButton toggle(int section, String title, String detail, boolean checked) {
        Switch toggle = new Switch(getContext());
        toggle.setContentDescription(title);
        toggle.setChecked(checked);
        toggle.setSwitchMinWidth(dp(44));
        int[][] states = {{android.R.attr.state_checked}, {}};
        host.bindPalette(toggle, () -> {
            toggle.setThumbTintList(new ColorStateList(states, new int[]{gold(), muted()}));
            toggle.setTrackTintList(new ColorStateList(states,
                new int[]{accentTint(0x80), host.palette().BORDER}));
        });
        row(section, title, detail, toggle, toggle::performClick);
        return toggle;
    }

    private Supplier<AndroidGameSettings.Tilt> tiltControls(AndroidGameSettings.Tilt initial) {
        CompoundButton toggle = toggle(TILT.section, TILT.title, TILT.hint, initial.enabled);
        LinearLayout card = box(false);
        card.setPadding(dp(15), dp(10), dp(15), dp(4));
        LinearLayout heading = box(true);
        heading.addView(label(DEGREES.title, 16, false), new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        TextView angle = label("", 15, false);
        heading.addView(angle, WRAP_CONTENT, WRAP_CONTENT);
        card.addView(heading, MATCH_PARENT, WRAP_CONTENT);

        LinearLayout track = box(true);
        SeekBar bar = new SeekBar(getContext());
        bar.setMax(DEGREES.values.length - 1);
        bar.setKeyProgressIncrement(1);
        bar.setProgress(DEGREES.index(initial.degrees));
        IntSupplier selected = () -> DEGREES.values[bar.getProgress()];
        Runnable refresh = () -> {
            String text = ANGLE + DEGREES.labels[bar.getProgress()];
            angle.setText(text);
            bar.setContentDescription(DEGREES.title + "，" + text);
        };
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar view, int progress, boolean user) { refresh.run(); }
            @Override public void onStartTrackingTouch(SeekBar view) {}
            @Override public void onStopTrackingTouch(SeekBar view) {}
        });
        refresh.run();
        track.addView(label(LOW, 13, true));
        track.addView(bar, new LinearLayout.LayoutParams(0, dp(48), 1));
        track.addView(label(HIGH, 13, true));
        card.addView(track, MATCH_PARENT, WRAP_CONTENT);
        CheckBox reverse = new CheckBox(getContext());
        reverse.setText(REVERSE.title);
        reverse.setTextSize(15);
        reverse.setChecked(initial.reversed);
        reverse.setMinHeight(dp(48));
        card.addView(reverse, MATCH_PARENT, WRAP_CONTENT);
        host.bindPalette(card, () -> {
            reverse.setTextColor(foreground());
            reverse.setButtonTintList(new ColorStateList(new int[][]{{android.R.attr.state_checked}, {}},
                new int[]{gold(), muted()}));
            card.setBackground(host.panel(tile(), host.palette().BORDER, 1));
            angle.setTextColor(gold());
            bar.setThumbTintList(ColorStateList.valueOf(gold()));
            bar.setProgressTintList(ColorStateList.valueOf(gold()));
            bar.setProgressBackgroundTintList(ColorStateList.valueOf(host.palette().BORDER));
        });
        Runnable enable = () -> {
            bar.setEnabled(toggle.isChecked());
            reverse.setEnabled(toggle.isChecked());
            card.setAlpha(toggle.isChecked() ? 1f : .5f);
        };
        toggle.setOnCheckedChangeListener((button, checked) -> enable.run());
        enable.run();
        groups[TILT.section].addView(card, MATCH_PARENT, WRAP_CONTENT);
        return () -> new AndroidGameSettings.Tilt(toggle.isChecked(), selected.getAsInt(), reverse.isChecked());
    }

    private TextView valueLabel(String value) {
        TextView text = label(value, 14, false);
        text.setGravity(Gravity.CENTER);
        text.setMinWidth(dp(82));
        text.setPadding(dp(10), dp(8), dp(10), dp(8));
        host.bindPalette(text, () -> {
            text.setTextColor(gold());
            text.setBackground(host.panel(accentTint(0x14), 0, 0));
        });
        return text;
    }

    private IntSupplier choice(int section, String title, String detail, String[] values,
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

    void bind(boolean fps, boolean graph, boolean debug, boolean hidden, AndroidGameSettings.Tilt initialTilt,
              boolean mobile, boolean pad, int samples, int mask, int limit, int filter, int distance, int scale,
              AndroidLauncherView.SaveDisplaySettings commit) {
        HashMap<LauncherSettings, Integer> draft = new HashMap<>();
        draft.put(MSAA, SceneSamples.selected(mask, samples));
        draft.put(FPS_LIMIT, limit);
        draft.put(ANISOTROPY, filter);
        draft.put(DISTANCE, distance);
        draft.put(RENDER_SCALE, scale);
        draft.put(MOBILE, mobile ? 1 : 0);
        draft.put(FORCE_PAD, pad ? 1 : 0);
        draft.put(FPS, fps ? 1 : 0);
        draft.put(GRAPH, graph ? 1 : 0);
        draft.put(DEBUG_MENU, debug ? 1 : 0);
        draft.put(HIDE_ARROW, hidden ? 1 : 0);

        HashMap<LauncherSettings, IntSupplier> choices = new HashMap<>();
        Supplier<AndroidGameSettings.Tilt> tilt = null;
        for (LauncherSettings item : ROWS) {
            if (item == EDIT_PAD) {
                row(item.section, item.title, item.hint, valueLabel(EDIT), () -> VirtualPadEditor.show(host.getContext()));
            } else if (item == TILT) {
                // Android presents all three motion settings in one card.
                tilt = tiltControls(initialTilt);
            } else if (item == DEGREES || item == REVERSE) {
                continue;
            } else if (item.values.length == 2) {
                CompoundButton toggle = toggle(item.section, item.title, item.hint, draft.get(item) != 0);
                toggle.setOnCheckedChangeListener((button, checked) -> draft.put(item, checked ? 1 : 0));
            } else {
                String hint = item != MSAA ? item.hint : mask == 0 ? NO_MSAA
                    : mask == SceneSamples.UNKNOWN ? UNKNOWN_MSAA : item.hint;
                choices.put(item, choice(item.section, item.title, hint, item.labels, item.index(draft.get(item)),
                    i -> item != MSAA || SceneSamples.supported(mask, item.values[i])));
            }
        }
        Supplier<AndroidGameSettings.Tilt> motion = tilt;
        save.setOnClickListener(v -> {
            for (LauncherSettings item : choices.keySet())
                draft.put(item, item.values[choices.get(item).getAsInt()]);
            commit.save(draft.get(FPS) != 0, draft.get(GRAPH) != 0, draft.get(DEBUG_MENU) != 0,
                draft.get(HIDE_ARROW) != 0, motion.get(), draft.get(MOBILE) != 0, draft.get(FORCE_PAD) != 0,
                draft.get(MSAA), draft.get(FPS_LIMIT), draft.get(ANISOTROPY), draft.get(DISTANCE), draft.get(RENDER_SCALE));
            dismiss();
        });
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
