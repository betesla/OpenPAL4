package org.pal4.port;

import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.graphics.Typeface;
import java.util.LinkedHashMap;
import java.util.Map;

/** Shared artwork for the layout editor and the in-game touch overlay. */
final class VirtualPadIcons {
    private VirtualPadIcons() {}

    // Persist the IDs, never the translated names or the palette order.
    private static final Map<String, String> TITLES = new LinkedHashMap<>();
    static {
        TITLES.put("interact", "对话与拾取");
        TITLES.put("talk", "对话");
        TITLES.put("hand", "拾取");
        TITLES.put("combo", "连击");
        TITLES.put("up", "向上");
        TITLES.put("down", "向下");
        TITLES.put("left", "向左");
        TITLES.put("right", "向右");
        TITLES.put("jump", "跳跃");
        TITLES.put("enter", "回车");
        TITLES.put("back", "返回");
        TITLES.put("leader", "切换领队");
        TITLES.put("rush", "变速与重复");
        TITLES.put("speed", "加速");
        TITLES.put("repeat", "重复");
        TITLES.put("field", "迷宫技能");
        TITLES.put("sign", "路标");
        TITLES.put("map", "地图");
        TITLES.put("compass", "罗盘");
        TITLES.put("portrait", "状态");
        TITLES.put("pouch", "物品");
        TITLES.put("armor", "装备");
        TITLES.put("lotus", "仙术");
        TITLES.put("forge", "铸造");
        TITLES.put("quest", "任务");
        TITLES.put("save", "存读档");
        TITLES.put("camera", "截图");
        TITLES.put("help", "帮助");
        TITLES.put("yes", "确认");
        TITLES.put("no", "取消");
        TITLES.put("sword", "普攻");
        TITLES.put("attack", "剑与星芒");
        TITLES.put("potion", "战斗物品");
        TITLES.put("flame", "特技");
        TITLES.put("guard", "防御");
        TITLES.put("flee", "逃跑");
        for (int i = 1; i <= 6; ++i) TITLES.put("page" + i, "数字 " + i);
        for (int i = 1; i <= 3; ++i) TITLES.put("swap" + i, "换人 " + i);
    }

    static String[] icons() { return TITLES.keySet().toArray(new String[0]); }

    static String title(String icon) { return TITLES.getOrDefault(icon, "通用"); }

    static String defaultIcon(String action) {
        if (action == null) return "yes";
        switch (action) {
            case "space": return "interact";
            case "up": case "down": case "left": case "right": return action;
            case "jump": return "jump";
            case "enter": return "enter";
            case "esc": return "back";
            case "tab": return "leader";
            case "r": return "rush";
            case "c": return "field";
            case "v": return "sign";
            case "m": return "map";
            case "f1": return "portrait";
            case "f2": return "pouch";
            case "f3": return "armor";
            case "f4": case "battle3": return "lotus";
            case "f5": return "forge";
            case "f6": return "quest";
            case "f7": return "save";
            case "f8": return "camera";
            case "f9": return "help";
            case "1": case "2": case "3": case "4": case "5": case "6": return "page" + action;
            case "a": return "yes";
            case "b": return "no";
            case "x": return "sword";
            case "battle1": return "attack";
            case "battle2": return "potion";
            case "battle4": return "flame";
            case "battle5": return "guard";
            case "battle6": return "flee";
            case "swap1": case "swap2": case "swap3": return action;
            default: return "yes";
        }
    }

    static void draw(Canvas canvas, float cx, float cy, float radius,
                     String icon, String label, boolean pressed) {
        if (!(radius > 0) || !Float.isFinite(radius)) return;
        Glyph glyph = Art.GLYPHS.get(icon);
        if (glyph == null) glyph = Art.GLYPHS.get("yes");
        boolean named = label != null && !label.isEmpty() && !label.equals(glyph.number);
        int outer = canvas.save();
        canvas.translate(cx, cy);
        canvas.scale(radius / 24f, radius / 24f);
        canvas.drawCircle(0, 0, 23.6f, pressed ? Art.ACTIVE : Art.BASE);
        canvas.drawCircle(0, 0, 23.35f, pressed ? Art.LIT : Art.RIM);
        canvas.drawPath(Art.CRESCENTS, pressed ? Art.LIT : Art.FILIGREE);

        int shape = canvas.save();
        canvas.translate(0, named ? -5.6f : 0);
        float zoom = (named ? .89f : 1.29f) * (pressed ? .93f : 1f);
        canvas.scale(zoom, zoom);
        canvas.translate(-12, -12);
        canvas.drawPath(glyph.ink, pressed ? Art.WHITE : Art.INK);
        canvas.drawPath(glyph.detail, pressed ? Art.BRIGHT : Art.GOLD);
        canvas.drawPath(glyph.solid, pressed ? Art.HIGHLIGHT : Art.FILL);
        if (glyph.number != null) canvas.drawText(glyph.number, 12, Art.NUMBER_BASELINE, Art.NUMBER);
        canvas.restoreToCount(shape);

        if (named) {
            // Keep the bottom corners inside the circle, even for wide CJK names.
            float scale = Math.min(9f / 32f, 30f / Math.max(1f, Art.LABEL.measureText(label)));
            canvas.translate(0, 11.1f);
            canvas.scale(scale, scale);
            canvas.drawText(label, 0, Art.LABEL_BASELINE, Art.LABEL);
        }
        canvas.restoreToCount(outer);
    }

    // Graphics objects are initialized once on first draw, not when loading settings.
    private static final class Art {
        static final Paint BASE = wash(0x92353438, 0xb3131315);
        static final Paint ACTIVE = wash(0xd198774c, 0xdc463726);
        static final Paint RIM = line(0xcbe9ce9c, .8f);
        static final Paint LIT = line(0xfff9e4b9, 1.15f);
        static final Paint FILIGREE = line(0xb0d3b68b, .65f);
        static final Paint INK = line(0xf7fffaf1, 1.78f);
        static final Paint WHITE = line(0xffffffff, 1.95f);
        static final Paint GOLD = line(0xf6e9c88a, 1.55f);
        static final Paint BRIGHT = line(0xffffe6ad, 1.7f);
        static final Paint FILL = color(0xf0e9ce9c);
        static final Paint HIGHLIGHT = color(0xfffff1d8);
        static final Paint LABEL = text(32f);
        static final Paint NUMBER = text(15.5f);
        static final float LABEL_BASELINE = -(LABEL.ascent() + LABEL.descent()) / 2;
        static final float NUMBER_BASELINE = 12 - (NUMBER.ascent() + NUMBER.descent()) / 2;
        static final Path CRESCENTS = new Path();
        static final Map<String, Glyph> GLYPHS = new LinkedHashMap<>();

        static {
            CRESCENTS.addArc(-21, -21, 21, 21, 209, 122);
            CRESCENTS.addArc(-21, -21, 21, 21, 29, 122);
            for (String id : TITLES.keySet()) GLYPHS.put(id, make(id));
        }

        private static Paint color(int argb) {
            Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
            p.setColor(argb);
            return p;
        }

        private static Paint wash(int top, int bottom) {
            Paint p = color(0xffffffff);
            p.setShader(new LinearGradient(0, -24, 0, 24, top, bottom, Shader.TileMode.CLAMP));
            return p;
        }

        private static Paint line(int argb, float width) {
            Paint p = color(argb);
            p.setStyle(Paint.Style.STROKE);
            p.setStrokeWidth(width);
            p.setStrokeCap(Paint.Cap.ROUND);
            p.setStrokeJoin(Paint.Join.ROUND);
            return p;
        }

        private static Paint text(float size) {
            Paint p = color(0xfffffbf4);
            p.setTypeface(Typeface.create("sans-serif-medium", Typeface.NORMAL));
            p.setTextAlign(Paint.Align.CENTER);
            p.setTextSize(size);
            p.setSubpixelText(true);
            return p;
        }
    }

    private static final class Glyph {
        final Path ink = new Path(), detail = new Path(), solid = new Path();
        String number;
    }

    private static void stroke(Path path, float... xy) {
        path.moveTo(xy[0], xy[1]);
        for (int i = 2; i < xy.length; i += 2) path.lineTo(xy[i], xy[i + 1]);
    }

    private static void star(Path p, float x, float y, float r) {
        p.moveTo(x, y - r);
        p.quadTo(x, y, x + r, y);
        p.quadTo(x, y, x, y + r);
        p.quadTo(x, y, x - r, y);
        p.quadTo(x, y, x, y - r);
        p.close();
    }

    private static void hand(Path p, float x, float y, float k) {
        p.moveTo(x, y + 6*k);
        p.lineTo(x + 4*k, y + 6*k);
        p.lineTo(x + 9*k, y + 8*k);
        p.lineTo(x + 14*k, y + 8*k);
        p.quadTo(x + 17*k, y + 5*k, x + 14*k, y + 4*k);
        p.lineTo(x + 10*k, y + 4*k);
        p.lineTo(x + 6*k, y + 2*k);
        p.lineTo(x, y + 2*k);
        p.moveTo(x + 1*k, y + 13*k);
        p.lineTo(x + 5*k, y + 13*k);
        p.quadTo(x + 11*k, y + 17*k, x + 15*k, y + 13*k);
        p.lineTo(x + 21*k, y + 7*k);
        p.quadTo(x + 22*k, y + 4*k, x + 19*k, y + 5*k);
        p.lineTo(x + 15*k, y + 8*k);
    }

    private static void loop(Path p) {
        p.moveTo(2, 12);
        p.quadTo(2, 5, 9, 5);
        stroke(p, 9, 5, 19, 5, 16, 2);
        p.moveTo(22, 12);
        p.quadTo(22, 19, 15, 19);
        stroke(p, 15, 19, 5, 19, 8, 22);
    }

    // All pictograms use a 24-unit square. Separate paths allow accents and
    // silhouettes to remain visible against both light terrain and night scenes.
    private static Glyph make(String id) {
        Glyph glyph = new Glyph();
        Path p = glyph.ink, a = glyph.detail, f = glyph.solid;
        switch (id) {
            case "up": case "down": case "left": case "right":
                stroke(p, 3, 13, 12, 4, 21, 13);
                stroke(p, 12, 4, 12, 19);
                stroke(a, 6, 18, 12, 12, 18, 18);
                android.graphics.Matrix rotation = new android.graphics.Matrix();
                rotation.setRotate("down".equals(id) ? 180 : "right".equals(id) ? 90 : "left".equals(id) ? -90 : 0, 12, 12);
                p.transform(rotation);
                a.transform(rotation);
                break;
            case "interact":
                p.addRoundRect(3, 2, 17, 11, 3, 3, Path.Direction.CW);
                stroke(p, 7, 11, 6, 14, 11, 11);
                stroke(a, 7, 6.5f, 13, 6.5f);
                hand(a, 3, 12, .72f);
                star(f, 20, 10, 3);
                break;
            case "talk":
                p.moveTo(9, 18);
                p.lineTo(4, 22); p.lineTo(5, 16);
                p.cubicTo(-2, 11, 3, 3, 12, 3);
                p.cubicTo(26, 3, 26, 19, 9, 18); p.close();
                for (int x = 8; x <= 16; x += 4) f.addCircle(x, 10.5f, 1, Path.Direction.CW);
                break;
            case "hand":
                hand(p, 1.5f, 7, .95f);
                star(f, 12, 5, 4);
                break;
            case "combo":
                stroke(p, 3, 12, 9, 4, 7, 11, 15, 4, 12, 13, 21, 8, 14, 20);
                stroke(a, 4, 19, 8, 15);
                star(f, 19, 4, 3);
                break;
            case "jump":
                p.moveTo(3, 18); p.quadTo(7, -5, 21, 8);
                stroke(p, 14, 9, 21, 8, 20, 2);
                stroke(a, 8, 20, 12, 15, 16, 20);
                break;
            case "enter":
                stroke(p, 21, 5, 21, 14, 4, 14);
                stroke(a, 10, 8, 4, 14, 10, 20);
                break;
            case "back":
                p.moveTo(4, 9); p.cubicTo(15, 8, 21, 10, 21, 20);
                stroke(a, 10, 3, 4, 9, 10, 15);
                break;
            case "leader":
                p.addCircle(9, 8, 3.5f, Path.Direction.CW);
                p.moveTo(2, 19); p.cubicTo(3, 11, 15, 11, 16, 19);
                a.moveTo(15, 5); a.cubicTo(20, 4, 21, 11, 16, 12);
                a.quadTo(21, 13, 22, 17);
                star(f, 8, 18, 3);
                break;
            case "rush": case "speed":
                if (id.equals("rush")) loop(a);
                stroke(p, 7, 8, 11, 12, 7, 16);
                stroke(p, 13, 8, 17, 12, 13, 16);
                if (id.equals("speed")) {
                    a.addArc(2, 2, 22, 22, 135, 270);
                    stroke(a, 10, 20, 14, 20);
                }
                break;
            case "repeat":
                loop(p);
                stroke(a, 16, 8, 19, 5, 16, 2);
                stroke(a, 8, 16, 5, 19, 8, 22);
                break;
            case "field":
                stroke(p, 12, 2, 17, 10, 12, 19, 7, 10); p.close();
                stroke(a, 2, 10, 5, 16, 12, 22, 19, 16, 22, 10);
                star(f, 12, 10, 3);
                break;
            case "sign":
                stroke(p, 4, 5, 17, 5, 21, 8, 17, 11, 4, 11); p.close();
                stroke(a, 10, 14, 6, 14, 3, 17, 6, 20, 10, 20);
                stroke(p, 13, 11, 13, 22); stroke(p, 13, 2, 13, 5);
                break;
            case "map":
                stroke(p, 2, 6, 9, 3, 15, 6, 22, 3, 22, 18, 15, 21, 9, 18, 2, 21); p.close();
                stroke(a, 9, 4, 9, 17); stroke(a, 15, 7, 15, 20);
                break;
            case "compass":
                p.addCircle(12, 12, 9, Path.Direction.CW);
                stroke(a, 17, 6, 14, 14, 7, 18, 10, 10); a.close();
                stroke(f, 17, 6, 14, 14, 10, 10); f.close();
                break;
            case "portrait":
                p.addCircle(12, 8, 4.5f, Path.Direction.CW);
                p.moveTo(4, 21); p.cubicTo(4, 12, 20, 12, 20, 21);
                stroke(a, 9, 16, 12, 19, 15, 16);
                star(f, 20, 7, 3);
                break;
            case "pouch":
                stroke(p, 9, 7, 6, 2, 12, 4, 18, 2, 15, 7);
                p.cubicTo(25, 16, 21, 22, 12, 22);
                p.cubicTo(3, 22, -1, 16, 9, 7);
                stroke(a, 7, 7, 17, 7);
                a.addCircle(12, 15, 3.5f, Path.Direction.CW);
                break;
            case "armor":
                stroke(p, 8, 3, 3, 6, 1, 12, 6, 13, 6, 21, 18, 21, 18, 13, 23, 12, 21, 6, 16, 3);
                p.quadTo(12, 10, 8, 3);
                stroke(a, 8, 9, 12, 12, 16, 9); stroke(a, 7, 17, 17, 17);
                break;
            case "lotus":
                p.moveTo(12, 20); p.cubicTo(5, 14, 7, 8, 12, 2);
                p.cubicTo(17, 8, 19, 14, 12, 20);
                a.moveTo(12, 20); a.quadTo(3, 20, 2, 9); a.quadTo(5, 10, 7, 12);
                a.moveTo(12, 20); a.quadTo(21, 20, 22, 9); a.quadTo(19, 10, 17, 12);
                star(f, 12, 12, 3);
                break;
            case "forge":
                stroke(p, 4, 8, 11, 2, 19, 10, 13, 16, 8, 11, 5, 12); p.close();
                stroke(a, 10, 14, 4, 20, 6, 22, 12, 16);
                star(f, 19, 18, 4);
                break;
            case "quest":
                stroke(p, 6, 18, 6, 5); p.quadTo(6, 2, 9, 2); p.lineTo(18, 2);
                p.quadTo(22, 2, 22, 7); p.lineTo(18, 7);
                p.moveTo(18, 3); p.lineTo(18, 18); p.quadTo(18, 22, 14, 22);
                p.lineTo(6, 22); p.quadTo(2, 22, 2, 18); p.lineTo(14, 18);
                stroke(a, 9, 11, 11, 13, 15, 8);
                break;
            case "save":
                stroke(p, 3, 4, 3, 20, 21, 20, 21, 7, 17, 3, 3, 3); p.close();
                stroke(a, 8, 4, 8, 9, 15, 9, 15, 4);
                stroke(p, 7, 20, 7, 14, 17, 14, 17, 20);
                break;
            case "camera":
                stroke(p, 3, 7, 7, 7, 9, 4, 15, 4, 17, 7, 22, 7, 22, 20, 2, 20, 2, 7); p.close();
                a.addCircle(12, 13, 4, Path.Direction.CW);
                f.addCircle(19, 10, 1, Path.Direction.CW);
                break;
            case "help":
                p.moveTo(7, 8); p.cubicTo(7, 1, 18, 1, 18, 8);
                p.cubicTo(18, 12, 12, 11, 12, 15);
                f.addCircle(12, 20, 1.6f, Path.Direction.CW);
                break;
            case "yes":
                stroke(p, 3, 12, 9, 18, 21, 5);
                break;
            case "no":
                stroke(p, 5, 5, 19, 19); stroke(p, 19, 5, 5, 19);
                break;
            case "sword": case "attack":
                stroke(p, 8, 13, 17, 4, 22, 2, 20, 7, 11, 16);
                stroke(a, 5, 11, 13, 19); stroke(p, 3, 21, 8, 16);
                if (id.equals("attack")) {
                    star(f, 6, 6, 4);
                    star(f, 19, 16, 3);
                }
                break;
            case "potion":
                stroke(p, 8, 3, 16, 3); stroke(p, 9, 3, 9, 8);
                p.cubicTo(0, 12, 4, 22, 12, 22); p.cubicTo(20, 22, 24, 12, 15, 8); p.lineTo(15, 3);
                stroke(a, 9, 15, 15, 15); stroke(a, 12, 12, 12, 18);
                break;
            case "flame":
                p.moveTo(12, 22); p.cubicTo(4, 22, 2, 15, 6, 8); p.quadTo(6, 11, 9, 12);
                p.quadTo(14, 8, 11, 2); p.quadTo(19, 6, 16, 13); p.quadTo(19, 12, 20, 9);
                p.cubicTo(23, 18, 17, 22, 12, 22);
                star(f, 12, 17, 4);
                break;
            case "guard":
                p.moveTo(12, 2); p.quadTo(16, 5, 21, 6);
                p.quadTo(21, 17, 12, 22); p.quadTo(3, 17, 3, 6); p.quadTo(8, 5, 12, 2);
                stroke(a, 12, 7, 12, 17); stroke(a, 8, 10, 16, 10);
                break;
            case "flee":
                p.addCircle(16, 4, 2.2f, Path.Direction.CW);
                stroke(p, 4, 11, 8, 7, 13, 8, 17, 12, 22, 12);
                stroke(p, 13, 8, 9, 14, 15, 16, 16, 22);
                stroke(a, 9, 14, 6, 19, 2, 19); stroke(a, 2, 15, 5, 15);
                break;
            default: // Numeric subpages and party changes.
                glyph.number = id.substring(4);
                if (id.startsWith("swap")) loop(a);
                else {
                    stroke(a, 6, 4, 3, 4, 3, 20, 6, 20);
                    stroke(a, 18, 4, 21, 4, 21, 20, 18, 20);
                }
                break;
        }
        return glyph;
    }
}
