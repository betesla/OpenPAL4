package org.pal4.port;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.DisplayCutout;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;
import android.widget.Toast;

import java.util.List;
import org.pal4.port.VirtualPadLayout.Button;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** One draft for all three contexts. Only Save and the explicit global reset write preferences. */
final class VirtualPadEditor extends Dialog {
    // Match the manager’s dark graphite panels and warm gold emphasis.
    private static final int BG = 0xff1a1a1d, PANEL = 0xff202024, TILE = 0xff353438;
    private static final int EDGE = 0xff4a494d, FG = 0xfff3f1ee, MUTED = 0xffb4b2b8;
    private static final int GOLD = 0xffe9ce9c, SELECTED = 0xff4a4033, INK = 0xff29272d;
    private static final int RED = 0xffefc0ad, WINE = 0xff423332;
    private static final int[] MODES = {VirtualPadLayout.FIELD, VirtualPadLayout.COMBAT, VirtualPadLayout.MENU};
    private static final String[] TITLES = {"探索", "战斗", "菜单"};

    private final VirtualPadLayout draft;
    private final FrameLayout root;
    private float unit, aspect;
    private int tab;
    private Button selected;
    private Pad canvas;
    private LinearLayout inspector;
    private View overlay;

    static void show(Context context) {
        VirtualPadEditor editor = new VirtualPadEditor(context);
        if (context instanceof Activity) {
            Activity owner = (Activity) context;
            int previous = owner.getRequestedOrientation();
            editor.setOnDismissListener(dialog -> {
                if (!owner.isFinishing() && !owner.isDestroyed()) owner.setRequestedOrientation(previous);
            });
            owner.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        }
        editor.show();
    }

    private VirtualPadEditor(Context context) {
        super(context, android.R.style.Theme_Material_NoActionBar_Fullscreen);
        draft = VirtualPadLayout.load(context);
        root = new FrameLayout(getContext());
        selectFirst();
    }

    private int mode() { return MODES[tab]; }
    private List<Button> buttons() { return draft.buttons(mode()); }
    private void selectFirst() { selected = buttons().isEmpty() ? null : buttons().get(0); }
    private int px(float value) { return Math.round(value * unit); }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        Window window = getWindow();
        AndroidLauncherView.enterFullscreen(window);
        window.setLayout(MATCH_PARENT, MATCH_PARENT);
        root.setBackgroundColor(BG);
        // Match the runtime overlay: all button centers use the safe rectangle.
        FrameLayout safe = new FrameLayout(getContext());
        if (Build.VERSION.SDK_INT >= 28) {
            root.setOnApplyWindowInsetsListener((view, insets) -> {
                DisplayCutout cutout = insets.getDisplayCutout();
                if (cutout == null) view.setPadding(0, 0, 0, 0);
                else view.setPadding(cutout.getSafeInsetLeft(), cutout.getSafeInsetTop(),
                    cutout.getSafeInsetRight(), cutout.getSafeInsetBottom());
                return insets;
            });
        }
        safe.addOnLayoutChangeListener((view, l, t, r, b, ol, ot, or, ob) -> {
            if (r <= l || b <= t || root.getHeight() == 0) return;
            // Multi-window and large-screen devices can ignore orientation requests.
            // Keep editing the game's landscape canvas even in a portrait window.
            float ratio = (float)Math.max(r-l, b-t) / Math.min(r-l, b-t);
            if (r-l == or-ol && b-t == ob-ot && aspect == ratio) return;
            aspect = ratio;
            unit = Math.min((r-l) / 720f, (b-t) / 360f);
            closeOverlay();
            build(safe);
        });
        root.addView(safe, MATCH_PARENT, MATCH_PARENT);
        setContentView(root);
    }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused) AndroidLauncherView.hideSystemBars(getWindow());
    }

    @SuppressWarnings("deprecation")
    @Override public void onBackPressed() {
        if (overlay != null) closeOverlay();
        else cancel();
    }

    private GradientDrawable shape(int fill, int edge, int radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(px(radius));
        if (edge != 0) d.setStroke(Math.max(1, px(1)), edge);
        return d;
    }

    private void tap(View view, int fill, int edge, Runnable action) {
        view.setBackground(new RippleDrawable(ColorStateList.valueOf(0x38f0d4a5), shape(fill, edge, 7), null));
        view.setFocusable(true);
        view.setOnClickListener(v -> action.run());
    }

    private LinearLayout stack(boolean horizontal) {
        LinearLayout box = new LinearLayout(getContext());
        // One finger owns an edit; a second must not delete the button or
        // switch modes while the first is still dragging on the canvas.
        box.setMotionEventSplittingEnabled(false);
        box.setOrientation(horizontal ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        box.setGravity(horizontal ? Gravity.CENTER_VERTICAL : Gravity.CENTER_HORIZONTAL);
        return box;
    }

    private TextView text(String value, int size, int color) {
        TextView label = new TextView(getContext());
        label.setText(value);
        label.setTextColor(color);
        label.setTextSize(TypedValue.COMPLEX_UNIT_PX, px(size));
        label.setIncludeFontPadding(false);
        label.setGravity(Gravity.CENTER);
        if (size >= 16) label.setTypeface(Typeface.DEFAULT_BOLD);
        return label;
    }

    private TextView action(String title, int fill, int color, Runnable handler) {
        TextView button = text(title, 14, color);
        tap(button, fill, fill == SELECTED ? 0xffa88d62 : 0, handler);
        return button;
    }

    // Positive values are design units, zero takes the remaining space.
    private void add(LinearLayout parent, View view, int width, int height, int gap) {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
            width > 0 ? px(width) : width, height > 0 ? px(height) : height,
            width == 0 || height == 0 ? 1 : 0);
        if (parent.getOrientation() == LinearLayout.HORIZONTAL) params.leftMargin = px(gap);
        else params.topMargin = px(gap);
        parent.addView(view, params);
    }

    private void build(FrameLayout safe) {
        safe.removeAllViews();
        LinearLayout layout = stack(false);
        layout.setPadding(px(14), px(10), px(14), px(12));
        safe.addView(layout, MATCH_PARENT, MATCH_PARENT);
        LinearLayout header = stack(true);
        add(layout, header, MATCH_PARENT, 44, 0);
        TextView title = text("虚拟按键布局", 19, GOLD);
        title.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        add(header, title, 0, MATCH_PARENT, 0);
        LinearLayout tabs = stack(true);
        tabs.setBackground(shape(PANEL, EDGE, 12));
        tabs.setPadding(px(4), px(4), px(4), px(4));
        for (int i = 0; i < MODES.length; ++i) {
            int index = i;
            TextView choice = action(TITLES[i], i == tab ? SELECTED : 0, i == tab ? GOLD : MUTED, () -> {
                if (tab == index) return;
                tab = index;
                selectFirst();
                build(safe);
            });
            choice.setSelected(i == tab);
            add(tabs, choice, 0, MATCH_PARENT, i == 0 ? 0 : 3);
        }
        add(header, tabs, 252, MATCH_PARENT, 0);
        LinearLayout commands = stack(true);
        commands.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        add(commands, action("取消", TILE, FG, this::cancel), 64, 38, 0);
        add(commands, action("保存", GOLD, INK, () -> finish(false)), 78, 38, 8);
        add(header, commands, 0, MATCH_PARENT, 0);

        LinearLayout body = stack(true);
        add(layout, body, MATCH_PARENT, 0, 10);
        LinearLayout left = stack(false);
        add(body, left, 0, MATCH_PARENT, 0);
        FrameLayout stage = new FrameLayout(getContext());
        add(left, stage, MATCH_PARENT, 0, 0);
        canvas = new Pad(false);
        stage.addView(canvas, new FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT, Gravity.CENTER));
        LinearLayout tools = stack(true);
        add(left, tools, MATCH_PARENT, 38, 9);
        add(tools, action("＋ 添加按键", SELECTED, GOLD, () -> choices(false)), 108, MATCH_PARENT, 0);
        add(tools, text("拖动按键调整位置", 12, MUTED), 0, MATCH_PARENT, 0);
        add(tools, action("全屏预览", TILE, FG, this::preview), 86, MATCH_PARENT, 0);
        add(tools, action("恢复默认", TILE, FG, this::resetOptions), 86, MATCH_PARENT, 7);

        ScrollView scroll = new ScrollView(getContext());
        scroll.setBackground(shape(PANEL, EDGE, 11));
        add(body, scroll, 196, MATCH_PARENT, 12);
        inspector = stack(false);
        inspector.setPadding(px(14), px(12), px(14), px(12));
        scroll.addView(inspector, MATCH_PARENT, WRAP_CONTENT);
        inspect();
    }

    private void finish(boolean clear) {
        if (clear ? VirtualPadLayout.clear(getContext()) : draft.save(getContext())) {
            dismiss();
        } else {
            Toast.makeText(getContext(), "未能保存按键布局，请重试", Toast.LENGTH_SHORT).show();
        }
    }

    private View icon(String key) {
        return new View(getContext()) {
            @Override protected void onDraw(Canvas c) {
                VirtualPadIcons.draw(c, getWidth()/2f, getHeight()/2f,
                    Math.min(getWidth(), getHeight()) * .46f, key, "", false);
            }
        };
    }

    private void inspect() {
        canvas.invalidate();
        inspector.removeAllViews();
        Button button = selected;
        LinearLayout caption = stack(true);
        add(inspector, caption, MATCH_PARENT, 24, 0);
        TextView name = text(button == null ? "按键设置" : VirtualPadLayout.name(mode(), button.action), 17, GOLD);
        name.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        add(caption, name, 0, MATCH_PARENT, 0);
        add(caption, text(buttons().size() + " 个按键", 12, MUTED), WRAP_CONTENT, MATCH_PARENT, 0);
        if (button == null) {
            add(inspector, text("本页还没有按键\n添加后可在画布上拖动", 14, MUTED), MATCH_PARENT, 115, 0);
            add(inspector, action("添加按键", SELECTED, GOLD, () -> choices(false)), MATCH_PARENT, 40, 0);
            return;
        }
        LinearLayout change = stack(true);
        tap(change, TILE, 0, () -> choices(true));
        change.setContentDescription("更换图标：" + VirtualPadIcons.title(button.icon));
        add(change, icon(button.icon), 44, 44, 6);
        add(change, text("更换图标  ›", 14, FG), 0, MATCH_PARENT, 0);
        add(inspector, change, MATCH_PARENT, 52, 10);

        LinearLayout labels = stack(true);
        TextView toggle = action(button.label ? "已开" : "已关", button.label ? SELECTED : TILE,
            button.label ? GOLD : MUTED, () -> { button.label = !button.label; inspect(); });
        toggle.setContentDescription(button.label ? "关闭按键名称" : "显示按键名称");
        add(labels, text("显示名称", 14, FG), WRAP_CONTENT, MATCH_PARENT, 0);
        add(labels, new View(getContext()), 0, 1, 0);
        add(labels, toggle, 60, 34, 0);
        add(inspector, labels, MATCH_PARENT, 40, 7);

        TextView size = text("", 13, MUTED);
        size.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        add(inspector, size, MATCH_PARENT, 22, 8);
        SeekBar slider = new SeekBar(getContext());
        slider.setContentDescription("按键大小");
        slider.setMax(130);
        slider.setProgressTintList(ColorStateList.valueOf(0xffd3b68b));
        slider.setProgressBackgroundTintList(ColorStateList.valueOf(0xff59585d));
        slider.setThumbTintList(ColorStateList.valueOf(GOLD));
        slider.setProgress(Math.round(button.size * 1000) - 70);
        Runnable update = () -> size.setText("按键大小    " +
            String.format(java.util.Locale.ROOT, "%.1f%%", button.size * 100));
        update.run();
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int progress, boolean user) {
                button.size = (70 + progress) / 1000f;
                update.run();
                canvas.invalidate();
            }
            @Override public void onStartTrackingTouch(SeekBar bar) {}
            @Override public void onStopTrackingTouch(SeekBar bar) {}
        });
        add(inspector, slider, MATCH_PARENT, 38, 0);
        add(inspector, action("移除按键", WINE, RED, () -> {
            buttons().remove(button);
            selectFirst();
            inspect();
        }), MATCH_PARENT, 38, 8);
    }

    private void closeOverlay() {
        if (overlay != null) root.removeView(overlay);
        overlay = null;
    }

    private LinearLayout panel(String title, int width) {
        closeOverlay();
        FrameLayout shade = new FrameLayout(getContext());
        shade.setBackgroundColor(0xbd0f0e10);
        shade.setOnClickListener(v -> closeOverlay());
        LinearLayout box = stack(false);
        box.setClickable(true);
        box.setPadding(px(16), px(12), px(16), px(16));
        box.setBackground(shape(PANEL, EDGE, 16));
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(px(width), WRAP_CONTENT, Gravity.CENTER);
        params.topMargin = params.bottomMargin = px(14);
        shade.addView(box, params);
        LinearLayout head = stack(true);
        TextView heading = text(title, 17, GOLD);
        heading.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        add(head, heading, 0, MATCH_PARENT, 0);
        add(head, action("关闭", TILE, MUTED, this::closeOverlay), 58, 34, 0);
        add(box, head, MATCH_PARENT, 36, 0);
        overlay = shade;
        root.addView(shade, MATCH_PARENT, MATCH_PARENT);
        return box;
    }

    private Button find(String action) {
        for (Button b : buttons()) if (b.action.equals(action)) return b;
        return null;
    }

    private void choices(boolean icons) {
        LinearLayout box = panel(icons ? "选择图标" : TITLES[tab] + " · 添加按键", 552);
        if (!icons) {
            LinearLayout options = stack(true);
            add(box, options, MATCH_PARENT, 36, 4);
            add(options, text("点击添加功能，已添加的按键可点击定位", 13, MUTED), 0, MATCH_PARENT, 0);
            if (mode() != VirtualPadLayout.FIELD) {
                add(options, action("＋ 四向键", SELECTED, GOLD, () -> {
                    draft.addDirections(mode(), aspect);
                    selected = find("up");
                    closeOverlay();
                    inspect();
                }), 110, MATCH_PARENT, 6);
            }
        }
        ScrollView scroll = new ScrollView(getContext());
        LinearLayout grid = stack(false);
        scroll.addView(grid, MATCH_PARENT, WRAP_CONTENT);
        add(box, scroll, MATCH_PARENT, WRAP_CONTENT, 5);
        String[] options = icons ? VirtualPadIcons.icons() : VirtualPadLayout.actions(mode());
        for (int start = 0; start < options.length; start += 4) {
            LinearLayout row = stack(true);
            add(grid, row, MATCH_PARENT, 62, 6);
            for (int i = start; i < start + 4; i++) {
                LinearLayout cell = stack(true);
                add(row, cell, 0, MATCH_PARENT, i == start ? 0 : 6);
                if (i >= options.length) continue;
                String key = options[i];
                Button existing = icons ? null : find(key);
                boolean active = icons ? key.equals(selected.icon) : existing != null;
                String glyph = icons ? key : active ? existing.icon : VirtualPadIcons.defaultIcon(key);
                String title = icons ? VirtualPadIcons.title(key) : VirtualPadLayout.name(mode(), key);
                add(cell, icon(glyph), 39, 39, 5);
                String binding = VirtualPadLayout.key(key).toUpperCase(java.util.Locale.ROOT);
                if (icons || key.equals("jump") || binding.equals(title)) {
                    add(cell, text(title, 13, active ? GOLD : FG), 0, MATCH_PARENT, 0);
                } else {
                    // Distinguish keyboard and controller bindings with the same role.
                    LinearLayout labels = stack(false);
                    labels.setGravity(Gravity.CENTER);
                    add(labels, text(title, 14, active ? GOLD : FG), MATCH_PARENT, 21, 0);
                    add(labels, text(binding, 11, active ? GOLD : MUTED), MATCH_PARENT, 16, 0);
                    add(cell, labels, 0, MATCH_PARENT, 0);
                    title += " " + binding;
                }
                cell.setContentDescription(title + (active ? icons ? "，已选" : "，已添加" : ""));
                tap(cell, active ? SELECTED : TILE, active ? GOLD : 0, () -> {
                    if (icons) selected.icon = key;
                    else {
                        if (existing == null) draft.add(mode(), key, aspect);
                        Button next = find(key);
                        if (next == null) {
                            Toast.makeText(getContext(), "空位不足，请先缩小或移动其他按键", Toast.LENGTH_SHORT).show();
                            return;
                        }
                        selected = next;
                    }
                    closeOverlay();
                    inspect();
                });
            }
        }
    }

    private void resetOptions() {
        LinearLayout box = panel("恢复默认", 406);
        add(box, action("重置当前页 · " + TITLES[tab], SELECTED, GOLD, () -> {
            draft.reset(mode());
            selectFirst();
            closeOverlay();
            inspect();
        }), MATCH_PARENT, 42, 13);
        add(box, text("仅重置当前布局，保存后生效", 13, MUTED), MATCH_PARENT, 28, 0);
        add(box, action("全部恢复为内置布局", WINE, RED, () -> {
            LinearLayout confirm = panel("恢复全部内置布局？", 406);
            add(confirm, text("将清除三套自定义布局及本次编辑，\n恢复后立即生效并退出编辑器。", 15, FG),
                MATCH_PARENT, 78, 6);
            add(confirm, action("确认恢复并退出", WINE, RED, () -> finish(true)), MATCH_PARENT, 42, 6);
        }), MATCH_PARENT, 42, 12);
    }

    private void preview() {
        Pad fullscreen = new Pad(true);
        fullscreen.setOnClickListener(v -> closeOverlay());
        FrameLayout shade = new FrameLayout(getContext());
        shade.setBackgroundColor(BG);
        shade.setOnClickListener(v -> closeOverlay());
        shade.addView(fullscreen, new FrameLayout.LayoutParams(MATCH_PARENT, MATCH_PARENT, Gravity.CENTER));
        overlay = shade;
        root.addView(shade, MATCH_PARENT, MATCH_PARENT);
        Toast.makeText(getContext(), "轻触屏幕返回编辑", Toast.LENGTH_SHORT).show();
    }

    private final class Pad extends View {
        private final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final boolean preview;
        private int pointer = -1;
        private float dx, dy;

        Pad(boolean preview) {
            super(VirtualPadEditor.this.getContext());
            this.preview = preview;
            setContentDescription(preview ? "轻触返回编辑" : "布局画布，拖动按键调整位置");
            setBackground(new GradientDrawable(GradientDrawable.Orientation.TL_BR,
                new int[] {0xff323135, 0xff27272b, 0xff202024}));
        }

        @Override protected void onMeasure(int widthSpec, int heightSpec) {
            int w = MeasureSpec.getSize(widthSpec), h = MeasureSpec.getSize(heightSpec);
            if (!preview || w < h) {
                w = Math.min(w, Math.round(h * aspect));
                h = Math.min(h, Math.round(w / aspect));
            }
            setMeasuredDimension(w, h);
        }

        @Override protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight();
            if (!preview) {
                pen.setStyle(Paint.Style.FILL);
                pen.setColor(0x39d8c098);
                float step = Math.max(1, px(19));
                for (float x = (w % step) / 2; x < w; x += step)
                    for (float y = (h % step) / 2; y < h; y += step)
                        c.drawCircle(x, y, unit, pen);
                pen.setStyle(Paint.Style.STROKE);
                pen.setStrokeWidth(unit);
                pen.setColor(EDGE);
                c.drawRect(0, 0, w, h, pen);
                pen.setColor(0xd9d3b68b);
                pen.setStrokeWidth(2 * unit);
                for (int corner = 0; corner < 4; ++corner) {
                    float x = (corner & 1) == 0 ? 0 : w;
                    float y = (corner & 2) == 0 ? 0 : h;
                    c.drawLine(x, y, x + (x == 0 ? 1 : -1) * px(17), y, pen);
                    c.drawLine(x, y, x, y + (y == 0 ? 1 : -1) * px(17), pen);
                }
                if (buttons().isEmpty()) {
                    pen.setStyle(Paint.Style.FILL);
                    pen.setTextAlign(Paint.Align.CENTER);
                    pen.setTextSize(px(16));
                    pen.setColor(MUTED);
                    c.drawText("点击「添加按键」开始布局", w/2, h/2, pen);
                }
                if (pointer >= 0 && selected != null) {
                    pen.setColor(0x8af0d4a5);
                    pen.setStrokeWidth(unit);
                    float x = selected.cx(w,h), y = selected.cy(w,h);
                    c.drawLine(x,0,x,h,pen);
                    c.drawLine(0,y,w,y,pen);
                }
            }
            for (Button b : buttons()) {
                VirtualPadIcons.draw(c, b.cx(w,h), b.cy(w,h), b.radius(w,h), b.icon,
                    b.label ? VirtualPadLayout.name(mode(), b.action) : "", !preview && pointer >= 0 && b == selected);
            }
            if (!preview && selected != null) {
                pen.setStyle(Paint.Style.STROKE);
                pen.setColor(GOLD);
                pen.setStrokeWidth(2 * unit);
                c.drawCircle(selected.cx(w,h), selected.cy(w,h), selected.radius(w,h) + 3 * unit, pen);
            }
        }

        private Button hit(float x, float y) {
            float w = getWidth(), h = getHeight();
            Button nearest = null;
            double best = Double.MAX_VALUE;
            for (Button b : buttons()) {
                double distance = Math.hypot(x - b.cx(w,h), y - b.cy(w,h));
                if (distance <= Math.max(17 * unit, b.radius(w,h)) &&
                        (distance < best || (distance == best && b == selected))) {
                    nearest = b;
                    best = distance;
                }
            }
            return nearest;
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            if (preview) return super.onTouchEvent(event);
            int action = event.getActionMasked();
            float w = getWidth(), h = getHeight();
            if (action == MotionEvent.ACTION_DOWN) {
                Button b = hit(event.getX(), event.getY());
                if (b == null) return false;
                pointer = event.getPointerId(0);
                dx = b.cx(w,h) - event.getX();
                dy = b.cy(w,h) - event.getY();
                selected = b;
                inspect();
            } else if (action == MotionEvent.ACTION_MOVE && pointer >= 0) {
                int i = event.findPointerIndex(pointer);
                if (i >= 0) {
                    float radius = selected.radius(w,h);
                    selected.x = Math.max(radius, Math.min(w-radius, event.getX(i)+dx)) / w;
                    selected.y = Math.max(radius, Math.min(h-radius, event.getY(i)+dy)) / h;
                }
            } else if (action == MotionEvent.ACTION_CANCEL || action == MotionEvent.ACTION_UP ||
                    (action == MotionEvent.ACTION_POINTER_UP && event.getPointerId(event.getActionIndex()) == pointer)) {
                pointer = -1;
                if (action == MotionEvent.ACTION_UP) performClick();
            }
            invalidate();
            return true;
        }

        @Override public boolean performClick() {
            super.performClick();
            return true;
        }
    }
}
