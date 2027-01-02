package org.pal4.port;

import org.junit.Test;
import java.lang.reflect.Constructor;
import java.util.Arrays;
import static org.junit.Assert.*;

public class VirtualPadLayoutTest {
    private static VirtualPadLayout fresh() throws Exception {
        Constructor<VirtualPadLayout> constructor = VirtualPadLayout.class.getDeclaredConstructor();
        constructor.setAccessible(true);
        return constructor.newInstance();
    }

    @Test public void defaultActionsAndMappings() throws Exception {
        VirtualPadLayout layout = fresh();
        assertFalse(layout.enabled());
        assertEquals(2, layout.buttons(VirtualPadLayout.FIELD).size());
        assertEquals(3, layout.buttons(VirtualPadLayout.COMBAT).size());
        assertTrue(layout.buttons(VirtualPadLayout.MENU).isEmpty());
        assertFalse(Arrays.asList(VirtualPadLayout.actions(VirtualPadLayout.FIELD)).contains("f12"));
        assertFalse(Arrays.asList(VirtualPadLayout.actions(VirtualPadLayout.MENU)).contains("f9"));
        assertEquals("锻冶", VirtualPadLayout.name(VirtualPadLayout.FIELD, "f5"));
        assertEquals("1", VirtualPadLayout.key("battle1"));
        assertEquals("6", VirtualPadLayout.key("battle6"));
        assertEquals("f3", VirtualPadLayout.key("swap3"));
        assertEquals("space", VirtualPadLayout.key("space"));
    }

    @Test public void contextualInteractionKeepsBindingAndIdleArt() throws Exception {
        VirtualPadLayout.Button button = fresh().buttons(VirtualPadLayout.FIELD).get(0);
        button.icon = "compass";
        assertEquals("space", VirtualPadLayout.key(button.action));
        assertEquals("对话", VirtualPadLayout.interactionLabel(1));
        assertEquals("talk", VirtualPadLayout.interactionIcon(1, button.icon));
        assertEquals("采集", VirtualPadLayout.interactionLabel(2));
        assertEquals("hand", VirtualPadLayout.interactionIcon(2, button.icon));
        for (int hint = 1; hint <= 5; hint++)
            assertTrue(Arrays.asList(VirtualPadIcons.icons()).contains(VirtualPadLayout.interactionIcon(hint, button.icon)));
        assertEquals("compass", VirtualPadLayout.interactionIcon(0, button.icon));
        assertEquals("交互", VirtualPadLayout.interactionLabel(99));
        assertEquals("连击", VirtualPadLayout.name(VirtualPadLayout.COMBAT, button.action));
    }

    @Test public void onlyGameActionsWithMatchingIcons() {
        for (int page = VirtualPadLayout.FIELD; page <= VirtualPadLayout.MENU; ++page) {
            for (String action : VirtualPadLayout.actions(page)) {
                assertFalse(action, Arrays.asList("w", "s", "d", "f", "ctrl", "f12")
                    .contains(VirtualPadLayout.key(action)));
                assertTrue(action, Arrays.asList(VirtualPadIcons.icons()).contains(VirtualPadIcons.defaultIcon(action)));
            }
        }
        assertEquals("交互", VirtualPadLayout.name(VirtualPadLayout.FIELD, "space"));
        assertEquals("连击", VirtualPadLayout.name(VirtualPadLayout.COMBAT, "space"));
        assertEquals("重复", VirtualPadLayout.name(VirtualPadLayout.COMBAT, "r"));
    }

    @Test public void directionsAreOptionalOutsideExploration() throws Exception {
        VirtualPadLayout layout = fresh();
        for (int page = VirtualPadLayout.FIELD; page <= VirtualPadLayout.MENU; ++page) {
            int before = layout.buttons(page).size();
            layout.addDirections(page, 2.2f);
            layout.addDirections(page, 2.2f);
            assertEquals(before + (page == VirtualPadLayout.FIELD ? 0 : 4), layout.buttons(page).size());
            if (page == VirtualPadLayout.FIELD) continue;
            java.util.List<VirtualPadLayout.Button> buttons = layout.buttons(page);
            VirtualPadLayout.Button up = buttons.get(before), down = buttons.get(before+1);
            VirtualPadLayout.Button left = buttons.get(before+2), right = buttons.get(before+3);
            assertTrue(up.y < left.y && left.y < down.y && left.x < up.x && up.x < right.x);
            assertTrue(!left.label && "left".equals(left.icon));
            if (page == VirtualPadLayout.COMBAT) {
                assertTrue(up.cy(1280,720) - up.radius(1280,720) > 460);
                assertTrue(right.cy(1280,720) - right.radius(1280,720) > 500);
                assertTrue(left.cx(1280,720) > left.radius(1280,720));
                assertTrue(down.cy(1280,720) + down.radius(1280,720) < 720);
            }
            left.x = .45f;
            layout.addDirections(page, 1.78f);
            assertEquals(.45f, left.x, .0001f);
        }
    }

    @Test public void clampedCenterAndNonOverlappingAdd() throws Exception {
        VirtualPadLayout layout = fresh();
        VirtualPadLayout.Button button = layout.buttons(VirtualPadLayout.FIELD).get(0);
        button.x = 0; button.y = 1; button.size = .2f;
        assertEquals(100f, button.radius(1800, 1000), .001f);
        assertEquals(100f, button.cx(1800, 1000), .001f);
        assertEquals(900f, button.cy(1800, 1000), .001f);
        layout.reset(VirtualPadLayout.MENU);
        layout.add(VirtualPadLayout.MENU, "1", 1.8f);
        VirtualPadLayout.Button first = layout.buttons(VirtualPadLayout.MENU).get(0);
        assertTrue(first.x >= .55f && first.y >= .5f);
        for (String action : VirtualPadLayout.actions(VirtualPadLayout.MENU)) layout.add(VirtualPadLayout.MENU, action, 1.8f);
        int count = layout.buttons(VirtualPadLayout.MENU).size();
        assertEquals(VirtualPadLayout.actions(VirtualPadLayout.MENU).length, count);
        layout.add(VirtualPadLayout.MENU, "1", 1.8f);
        assertEquals(count, layout.buttons(VirtualPadLayout.MENU).size());
        layout.add(VirtualPadLayout.COMBAT, "space", 1.8f);
        assertEquals("combo", layout.buttons(VirtualPadLayout.COMBAT).get(3).icon);
        for (int i = 0; i < count; ++i) for (int j = 0; j < i; ++j) {
            VirtualPadLayout.Button a = layout.buttons(VirtualPadLayout.MENU).get(i);
            VirtualPadLayout.Button b = layout.buttons(VirtualPadLayout.MENU).get(j);
            double distance = Math.hypot(a.cx(1800, 1000)-b.cx(1800, 1000), a.cy(1800, 1000)-b.cy(1800, 1000));
            assertTrue(distance + .001 >= a.radius(1800, 1000) + b.radius(1800, 1000));
        }
    }
}
