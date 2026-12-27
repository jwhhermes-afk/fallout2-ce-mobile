package com.alexbatalov.fallout2ce;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

public class HeldOrientationTest {
    @Test
    public void phoneTurnsAndStays() {
        HeldOrientation held = new HeldOrientation(true);
        assertEquals(HeldOrientation.UNKNOWN, held.current(0));
        held.turned(3, 0);
        assertEquals(HeldOrientation.UNKNOWN, held.current(200));
        // No more changes told: held still.
        assertEquals(HeldOrientation.UPRIGHT, held.current(400));
        // Half way: as it was.
        held.turned(45, 1000);
        assertEquals(HeldOrientation.UPRIGHT, held.current(3000));
        held.turned(80, 3000);
        held.turned(92, 3200);
        assertEquals(HeldOrientation.SIDEWAYS, held.current(3400));
        // Flat, then upside down: as it was.
        held.turned(-1, 4000);
        held.turned(180, 5000);
        assertEquals(HeldOrientation.SIDEWAYS, held.current(6000));
        held.turned(270, 6000);
        assertEquals(HeldOrientation.SIDEWAYS, held.current(7000));
        held.turned(350, 7000);
        assertEquals(HeldOrientation.UPRIGHT, held.current(7400));
    }

    @Test
    public void shortSwingDoesNotTurn() {
        HeldOrientation held = new HeldOrientation(true);
        held.turned(0, 0);
        held.turned(1, 400);
        held.turned(85, 500);
        held.turned(10, 700);
        assertEquals(HeldOrientation.UPRIGHT, held.current(2000));
    }

    @Test
    public void tabletNaturallySideways() {
        HeldOrientation held = new HeldOrientation(false);
        held.turned(180, 0);
        assertEquals(HeldOrientation.SIDEWAYS, held.current(400));
        held.turned(90, 1000);
        assertEquals(HeldOrientation.UPRIGHT, held.current(1400));
        held.turned(355, 2000);
        assertEquals(HeldOrientation.SIDEWAYS, held.current(2400));
    }
}
