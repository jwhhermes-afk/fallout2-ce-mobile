package com.alexbatalov.fallout2ce;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class CardArtTest {
    @Test
    public void numbersOfPictures() {
        assertEquals(0, CardArt.numberOf("000 Сила.png"));
        assertEquals(7, CardArt.numberOf("Рисунки/007.PNG"));
        assertEquals(173, CardArt.numberOf("a\\b/173_name.jpeg"));
        assertEquals(12, CardArt.numberOf("012 name (1).webp"));
    }

    @Test
    public void otherFiles() {
        assertEquals(-1, CardArt.numberOf("Сила.png"));
        assertEquals(-1, CardArt.numberOf("1000021013.jpg"));
        assertEquals(-1, CardArt.numberOf("007 text.txt"));
        assertEquals(-1, CardArt.numberOf("__MACOSX/._007 Name.png"));
        assertEquals(-1, CardArt.numberOf("12.png"));
        assertEquals(-1, CardArt.numberOf(".png"));
        assertEquals(-1, CardArt.numberOf("00.png"));
    }

    @Test
    public void originalsAreLeftOut() {
        assertTrue(CardArt.isOriginal(new int[] { 0xFFA07838, 0xFF000000 }));
        assertFalse(CardArt.isOriginal(new int[] { 0xFF0E1814, 0xFF8CFFA0 }));
        assertFalse(CardArt.isOriginal(new int[] { 0xFFFFFFFF, 0xFF000000 }));
    }
}
