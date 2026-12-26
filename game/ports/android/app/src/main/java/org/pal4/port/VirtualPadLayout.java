package org.pal4.port;

import android.content.Context;
import android.content.SharedPreferences;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Editable layouts use normalized canvas centers and a diameter relative to the short edge. */
final class VirtualPadLayout {
    static final int FIELD = 1, COMBAT = 2, MENU = 3;
    private static final String PREFS = "pal4_virtual_pad", DATA = "layout", ENABLED = "enabled";
    private static final int VERSION = 1, MAX_BUTTONS = 64;
    private static final float MIN_SIZE = .07f, MAX_SIZE = .20f, DEFAULT_SIZE = .11f;
    private static final String[][] ACTIONS = {
        {},
        {"space","jump","enter","esc","tab","r","c","v","m","f1","f2","f3","f4","f5","f6","f7","f8","f9"},
        {"up","down","left","right","a","b","x","space","enter","esc","r","battle1","battle2","battle3","battle4","battle5","battle6","swap1","swap2","swap3","f8"},
        {"up","down","left","right","1","2","3","4","5","6","esc","enter","tab","f1","f2","f3","f4","f5","f6","f7","f8"}
    };
    private static final List<String> DIRECTIONS = Arrays.asList("up","down","left","right");
    private final List<Button>[] modes;
    private boolean enabled;

    @SuppressWarnings("unchecked")
    private VirtualPadLayout() {
        modes = (List<Button>[]) new List<?>[4];
        for (int mode = FIELD; mode <= MENU; ++mode) modes[mode] = new ArrayList<>();
        for (int mode = FIELD; mode <= MENU; ++mode) reset(mode);
    }

    static final class Button {
        String action, icon;
        boolean label;
        float x, y, size;
        Button(String action, String icon, boolean label, float x, float y, float size) {
            this.action = action; this.icon = icon; this.label = label;
            this.x = x; this.y = y; this.size = size;
        }
        float radius(float width, float height) {
            if (!finite(width) || !finite(height) || width <= 0 || height <= 0) return 0;
            return clamp(finite(size) ? size : DEFAULT_SIZE, MIN_SIZE, MAX_SIZE) * Math.min(width, height) * .5f;
        }
        float cx(float width, float height) {
            float r = radius(width, height);
            return width > 0 && finite(width) ? clamp((finite(x) ? x : .5f) * width, r, width-r) : 0;
        }
        float cy(float width, float height) {
            float r = radius(width, height);
            return height > 0 && finite(height) ? clamp((finite(y) ? y : .5f) * height, r, height-r) : 0;
        }
    }

    static VirtualPadLayout load(Context context) {
        VirtualPadLayout fallback = new VirtualPadLayout();
        SharedPreferences prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        try {
            if (!prefs.getBoolean(ENABLED, false)) return fallback;
            String raw = prefs.getString(DATA, null);
            if (raw == null || raw.length() > 65536) return fallback;
            JSONObject json = new JSONObject(raw);
            if (json.getInt("version") != VERSION) return fallback;
            VirtualPadLayout result = new VirtualPadLayout();
            for (int mode = FIELD; mode <= MENU; ++mode) {
                JSONArray array = json.getJSONArray(Integer.toString(mode));
                if (array.length() > MAX_BUTTONS) return fallback;
                List<Button> list = result.modes[mode]; list.clear();
                Set<String> seen = new HashSet<>();
                for (int i = 0; i < array.length(); ++i) {
                    JSONObject item = array.getJSONObject(i);
                    Button b = new Button(item.getString("action"), item.getString("icon"), item.getBoolean("label"),
                        (float)item.getDouble("x"), (float)item.getDouble("y"), (float)item.getDouble("size"));
                    if (!valid(mode, b) || !seen.add(b.action)) return fallback;
                    list.add(b);
                }
            }
            result.enabled = true;
            return result;
        } catch (JSONException | ClassCastException e) { return fallback; }
    }

    boolean enabled() { return enabled; }

    boolean save(Context context) {
        try {
            JSONObject json = new JSONObject(); json.put("version", VERSION);
            for (int mode = FIELD; mode <= MENU; ++mode) {
                if (modes[mode].size() > MAX_BUTTONS) return false;
                JSONArray array = new JSONArray();
                Set<String> seen = new HashSet<>();
                for (Button b : modes[mode]) {
                    if (!valid(mode, b) || !seen.add(b.action)) return false;
                    JSONObject item = new JSONObject();
                    item.put("action", b.action); item.put("icon", b.icon); item.put("label", b.label);
                    item.put("x", b.x); item.put("y", b.y); item.put("size", b.size); array.put(item);
                }
                json.put(Integer.toString(mode), array);
            }
            boolean saved = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putString(DATA, json.toString()).putBoolean(ENABLED, true).commit();
            if (saved) enabled = true;
            return saved;
        } catch (JSONException | ClassCastException e) { return false; }
    }

    static boolean clear(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().remove(DATA).remove(ENABLED).commit();
    }

    void reset(int mode) {
        List<Button> list = buttons(mode); list.clear();
        // Match the existing native HUD at a 16:9 landscape reference canvas.
        // Stored centers remain normalized so users can adjust other aspects.
        if (mode == FIELD) {
            Button interact = button("space", .91f, .80f); interact.size = .104f; list.add(interact);
            Button jump = button("jump", .83125f, .80f); jump.size = .104f; list.add(jump);
        } else if (mode == COMBAT) {
            Button a = button("a", .8622f, .855f); a.size = .09f; list.add(a);
            Button b = button("b", .92125f, .75f); b.size = .09f; list.add(b);
            Button x = button("x", .8031f, .75f); x.size = .09f; list.add(x);
        }
    }

    List<Button> buttons(int mode) {
        if (mode < FIELD || mode > MENU) throw new IllegalArgumentException("invalid virtual pad mode");
        return modes[mode];
    }

    static boolean isDirection(String action) { return DIRECTIONS.contains(action); }

    void addDirections(int mode, float aspect) {
        for (String action : DIRECTIONS) add(mode, action, aspect);
    }

    private static boolean clearAt(List<Button> list, float w, float h, float x, float y, float radius) {
        for (Button other : list) {
            float dx = x - other.cx(w, h), dy = y - other.cy(w, h);
            float min = radius + other.radius(w, h);
            if (dx * dx + dy * dy < min * min) return false;
        }
        return true;
    }

    void add(int mode, String action, float aspect) {
        List<Button> list = buttons(mode);
        if (!Arrays.asList(ACTIONS[mode]).contains(action) || list.size() >= MAX_BUTTONS ||
            !finite(aspect) || aspect <= 0) return;
        for (Button button : list) if (action.equals(button.action)) return;
        // Search on a physical-pixel grid. If full, leave the list unchanged.
        float width = aspect, height = 1f, radius = DEFAULT_SIZE * Math.min(width, height) * .5f;
        // Leave room for the selection ring and Android edge gestures on insertion.
        float margin = radius + .035f * Math.min(width, height);
        // Individual arrows and the one-tap set use the same physical cross.
        // Do not move a key the user has already positioned.
        if (isDirection(action)) {
            float shortEdge = Math.min(width, height);
            // Leave the mid-left battle item/skill list unobstructed.
            boolean combat = mode == COMBAT;
            float step = combat ? .105f : .13f;
            float x = shortEdge * ((combat ? .174f : .25f) +
                ("left".equals(action) ? -step : "right".equals(action) ? step : 0));
            float y = height * (combat ? .814f : .66f) +
                shortEdge * ("up".equals(action) ? -step : "down".equals(action) ? step : 0);
            if (clearAt(list, width, height, x, y, radius)) {
                list.add(button(action, x / width, y / height));
                return;
            }
        }
        for (int pass = 0; pass < 2; ++pass) for (int row = 40; row >= 0; --row) for (int col = 40; col >= 0; --col) {
            float px = margin + (width - 2 * margin) * col / 40f;
            float py = margin + (height - 2 * margin) * row / 40f;
            if (pass == 0 && (px / width < .55f || py / height < .5f)) continue;
            if (clearAt(list, width, height, px, py, radius)) {
                Button added = button(action, px / width, py / height);
                if (mode == COMBAT && "space".equals(action)) added.icon = "combo";
                list.add(added); return;
            }
        }
    }

    static String[] actions(int mode) {
        if (mode < FIELD || mode > MENU) throw new IllegalArgumentException("invalid virtual pad mode");
        return ACTIONS[mode].clone();
    }

    static String key(String action) {
        if (action != null && action.matches("battle[1-6]")) return action.substring(6);
        if (action != null && action.matches("swap[1-3]")) return "f" + action.substring(4);
        return action;
    }

    // Matches core/scene/interaction_hint.h. These are presentation overrides,
    // not additional bindings: the same Space contact always reaches the game.
    static String interactionLabel(int hint) {
        switch (hint) {
            case 1: return "对话";
            case 2: return "采集";
            case 3: return "操作";
            case 4: return "攀爬";
            case 5: return "存档";
            default: return "交互";
        }
    }

    static String interactionIcon(int hint, String idle) {
        switch (hint) {
            case 1: return "talk";
            case 2: return "hand";
            case 3: return "forge";
            case 4: return "jump";
            case 5: return "save";
            default: return idle;
        }
    }

    static String name(int mode, String action) {
        if (mode < FIELD || mode > MENU || !Arrays.asList(ACTIONS[mode]).contains(action)) return action;
        switch (action) {
            case "up": return "上"; case "down": return "下";
            case "left": return "左"; case "right": return "右";
            case "space": return mode == COMBAT ? "连击" : "交互";
            case "jump": return "跳跃"; case "enter": return "确认"; case "esc": return mode == FIELD ? "队伍" : "取消";
            case "tab": return mode == FIELD ? "换队长" : "切换";
            case "r": return mode == COMBAT ? "重复" : "变速";
            case "c": return "迷宫技能"; case "v": return "路标"; case "m": return "小地图";
            case "a": return "确认"; case "b": return "取消"; case "x": return "普攻";
            case "battle1": return "攻击"; case "battle2": return "物品"; case "battle3": return "仙术";
            case "battle4": return "特技"; case "battle5": return "防御"; case "battle6": return "逃跑";
            case "swap1": return "换人1"; case "swap2": return "换人2"; case "swap3": return "换人3";
            case "f1": return "状态"; case "f2": return "物品"; case "f3": return "装备";
            case "f4": return "仙术"; case "f5": return "锻冶"; case "f6": return "任务";
            case "f7": return "存读"; case "f8": return "截图"; case "f9": return "帮助";
            default: return action;
        }
    }

    private static Button button(String action, float x, float y) {
        return new Button(action, VirtualPadIcons.defaultIcon(action), !isDirection(action), x, y, DEFAULT_SIZE);
    }
    private static boolean valid(int mode, Button b) {
        return b != null && b.action != null && Arrays.asList(ACTIONS[mode]).contains(b.action) &&
            b.icon != null && Arrays.asList(VirtualPadIcons.icons()).contains(b.icon) && finite(b.x) && finite(b.y) && finite(b.size) &&
            b.x >= 0 && b.x <= 1 && b.y >= 0 && b.y <= 1 && b.size >= MIN_SIZE && b.size <= MAX_SIZE;
    }
    private static boolean finite(float x) { return !Float.isNaN(x) && !Float.isInfinite(x); }
    private static float clamp(float n, float low, float high) { return Math.max(low, Math.min(high, n)); }
}
