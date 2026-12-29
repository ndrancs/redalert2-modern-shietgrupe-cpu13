// SPDX-License-Identifier: GPL-3.0-or-later
package io.github.ra2native.RA2;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;

import java.util.Locale;

/**
 * Procedural high-DPI vector icon generator used ONLY as a fallback whenever a mod
 * does not ship its own PNG icon (mod artwork always takes priority).
 * All icons are tinted dynamically from the active shell accent & label palette.
 * 100% clean-room Android Canvas vector art (GPL-3.0-or-later).
 */
final class ModIconFactory {

    private ModIconFactory() {
    }

    static Bitmap menuIcon(String actionId, int sizePx, int accentRgb, int fgRgb) {
        int sz = Math.max(24, sizePx);
        Bitmap bmp = Bitmap.createBitmap(sz, sz, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(bmp);
        float s = sz;
        float cx = s * 0.5f;
        float cy = s * 0.5f;
        float sw = Math.max(1.8f, s * 0.085f);

        Paint accent = strokePaint(0xFF000000 | (accentRgb & 0xFFFFFF), sw);
        Paint fg = strokePaint(0xFF000000 | (fgRgb & 0xFFFFFF), sw);
        Paint fillAcc = fillPaint(0xFF000000 | (accentRgb & 0xFFFFFF));
        Paint fillFg = fillPaint(0xFF000000 | (fgRgb & 0xFFFFFF));

        String id = actionId != null ? actionId.toLowerCase(Locale.ROOT) : "";
        switch (id) {
            case "skirmish": {
                // Tactical crosshair reticle
                c.drawCircle(cx, cy, s * 0.30f, accent);
                c.drawCircle(cx, cy, s * 0.09f, fillFg);
                c.drawLine(cx, s * 0.08f, cx, s * 0.28f, fg);
                c.drawLine(cx, s * 0.72f, cx, s * 0.92f, fg);
                c.drawLine(s * 0.08f, cy, s * 0.28f, cy, fg);
                c.drawLine(s * 0.72f, cy, s * 0.92f, cy, fg);
                break;
            }
            case "campaign": {
                // Command star inside medal ring
                c.drawCircle(cx, cy, s * 0.40f, accent);
                Path star = makeStar(cx, cy, s * 0.28f, s * 0.12f, 5);
                c.drawPath(star, fillFg);
                break;
            }
            case "lan": {
                // Three linked LAN network nodes
                c.drawLine(cx, s * 0.24f, s * 0.24f, s * 0.74f, fg);
                c.drawLine(cx, s * 0.24f, s * 0.76f, s * 0.74f, fg);
                c.drawLine(s * 0.24f, s * 0.74f, s * 0.76f, s * 0.74f, fg);
                c.drawCircle(cx, s * 0.24f, s * 0.12f, fillAcc);
                c.drawCircle(s * 0.24f, s * 0.74f, s * 0.11f, fillFg);
                c.drawCircle(s * 0.76f, s * 0.74f, s * 0.11f, fillFg);
                break;
            }
            case "cncnet": {
                // Multiplayer globe with meridian
                c.drawCircle(cx, cy, s * 0.36f, accent);
                c.drawOval(new RectF(cx - s * 0.17f, cy - s * 0.36f, cx + s * 0.17f, cy + s * 0.36f), fg);
                c.drawLine(cx - s * 0.36f, cy, cx + s * 0.36f, cy, fg);
                break;
            }
            case "load": {
                // Folder / load tray with down arrow
                c.drawRoundRect(new RectF(s * 0.16f, s * 0.56f, s * 0.84f, s * 0.84f), s * 0.08f, s * 0.08f, accent);
                c.drawLine(cx, s * 0.14f, cx, s * 0.58f, fg);
                Path arr = new Path();
                arr.moveTo(cx - s * 0.18f, s * 0.42f);
                arr.lineTo(cx, s * 0.62f);
                arr.lineTo(cx + s * 0.18f, s * 0.42f);
                c.drawPath(arr, fg);
                break;
            }
            case "options": {
                // Precision gear
                for (int i = 0; i < 8; ++i) {
                    double a = i * Math.PI / 4.0;
                    float x1 = cx + (float) Math.cos(a) * s * 0.28f;
                    float y1 = cy + (float) Math.sin(a) * s * 0.28f;
                    float x2 = cx + (float) Math.cos(a) * s * 0.43f;
                    float y2 = cy + (float) Math.sin(a) * s * 0.43f;
                    c.drawLine(x1, y1, x2, y2, accent);
                }
                c.drawCircle(cx, cy, s * 0.25f, fg);
                c.drawCircle(cx, cy, s * 0.10f, fillAcc);
                break;
            }
            case "extras":
            case "credits": {
                // Shield with info mark
                Path sh = new Path();
                sh.moveTo(cx, s * 0.12f);
                sh.lineTo(s * 0.82f, s * 0.26f);
                sh.lineTo(s * 0.74f, s * 0.66f);
                sh.lineTo(cx, s * 0.90f);
                sh.lineTo(s * 0.26f, s * 0.66f);
                sh.lineTo(s * 0.18f, s * 0.26f);
                sh.close();
                c.drawPath(sh, accent);
                c.drawCircle(cx, s * 0.36f, s * 0.055f, fillFg);
                c.drawLine(cx, s * 0.48f, cx, s * 0.72f, fg);
                break;
            }
            case "exit": {
                // Power symbol
                c.drawArc(new RectF(s * 0.18f, s * 0.22f, s * 0.82f, s * 0.86f), -50f, 280f, false, accent);
                c.drawLine(cx, s * 0.12f, cx, s * 0.50f, fg);
                break;
            }
            case "classic": {
                // Classic CRT monitor
                c.drawRoundRect(new RectF(s * 0.14f, s * 0.18f, s * 0.86f, s * 0.68f), s * 0.09f, s * 0.09f, accent);
                c.drawLine(cx, s * 0.68f, cx, s * 0.82f, fg);
                c.drawLine(s * 0.30f, s * 0.82f, s * 0.70f, s * 0.82f, fg);
                break;
            }
            default: {
                // External link / generic arrow badge
                c.drawRoundRect(new RectF(s * 0.16f, s * 0.24f, s * 0.74f, s * 0.82f), s * 0.08f, s * 0.08f, fg);
                c.drawLine(s * 0.44f, s * 0.54f, s * 0.84f, s * 0.14f, accent);
                c.drawLine(s * 0.60f, s * 0.14f, s * 0.84f, s * 0.14f, accent);
                c.drawLine(s * 0.84f, s * 0.14f, s * 0.84f, s * 0.38f, accent);
                break;
            }
        }
        return bmp;
    }

    static Bitmap factionBadge(int sideIndex, String sideName, int sizePx, int accentRgb, int fgRgb) {
        int w = Math.max(28, sizePx);
        int h = Math.max(18, Math.round(w * 0.64f));
        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(bmp);

        // Deterministic faction tint mixed cleanly with theme accent
        int hash = (sideName != null ? sideName.toLowerCase(Locale.ROOT).hashCode() : 0) ^ (sideIndex * 0x45D9F3B);
        int[] palette = {0x3A82F6, 0xE03E3E, 0x9B51E0, 0x22C55E, 0xF59E0B, 0x06B6D4, 0xEC4899, 0xEAB308};
        int tint = palette[Math.abs(hash) % palette.length];
        Paint bg = fillPaint(0xDD000000 | tint);
        Paint border = strokePaint(0xFF000000 | (accentRgb & 0xFFFFFF), Math.max(1.4f, h * 0.08f));
        Paint glyph = fillPaint(0xF5FFFFFF);

        RectF box = new RectF(1.5f, 1.5f, w - 1.5f, h - 1.5f);
        c.drawRoundRect(box, h * 0.18f, h * 0.18f, bg);
        c.drawRoundRect(box, h * 0.18f, h * 0.18f, border);

        float cx = w * 0.5f;
        float cy = h * 0.5f;
        int shapeKind = Math.abs(sideIndex) % 5;
        switch (shapeKind) {
            case 0:
                c.drawPath(makeStar(cx, cy, h * 0.30f, h * 0.13f, 5), glyph);
                break;
            case 1: {
                Path p = new Path();
                p.moveTo(cx, h * 0.22f);
                p.lineTo(cx + h * 0.34f, h * 0.72f);
                p.lineTo(cx - h * 0.34f, h * 0.72f);
                p.close();
                c.drawPath(p, glyph);
                break;
            }
            case 2: {
                Path p = new Path();
                p.moveTo(cx, h * 0.18f);
                p.lineTo(cx + h * 0.30f, cy);
                p.lineTo(cx, h * 0.82f);
                p.lineTo(cx - h * 0.30f, cy);
                p.close();
                c.drawPath(p, glyph);
                break;
            }
            case 3: {
                Path p = new Path();
                p.moveTo(cx - h * 0.34f, h * 0.30f);
                p.lineTo(cx, h * 0.76f);
                p.lineTo(cx + h * 0.34f, h * 0.30f);
                p.lineTo(cx + h * 0.20f, h * 0.30f);
                p.lineTo(cx, h * 0.56f);
                p.lineTo(cx - h * 0.20f, h * 0.30f);
                p.close();
                c.drawPath(p, glyph);
                break;
            }
            default: {
                c.drawCircle(cx, cy, h * 0.26f, strokePaint(0xF5FFFFFF, Math.max(1.5f, h * 0.09f)));
                c.drawCircle(cx, cy, h * 0.10f, glyph);
                break;
            }
        }
        return bmp;
    }

    static Bitmap randomBadge(int sizePx, int accentRgb, int fgRgb) {
        int w = Math.max(28, sizePx);
        int h = Math.max(18, Math.round(w * 0.64f));
        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(bmp);
        Paint bg = fillPaint(0xDD25303A);
        Paint border = strokePaint(0xFF000000 | (accentRgb & 0xFFFFFF), Math.max(1.4f, h * 0.08f));
        RectF box = new RectF(1.5f, 1.5f, w - 1.5f, h - 1.5f);
        c.drawRoundRect(box, h * 0.18f, h * 0.18f, bg);
        c.drawRoundRect(box, h * 0.18f, h * 0.18f, border);

        Paint txt = new Paint(Paint.ANTI_ALIAS_FLAG);
        txt.setColor(0xFF000000 | (fgRgb & 0xFFFFFF));
        txt.setTextAlign(Paint.Align.CENTER);
        txt.setTextSize(h * 0.70f);
        txt.setFakeBoldText(true);
        Paint.FontMetrics fm = txt.getFontMetrics();
        c.drawText("?", w * 0.5f, h * 0.5f - (fm.ascent + fm.descent) * 0.5f, txt);
        return bmp;
    }

    private static Paint strokePaint(int color, float width) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(width);
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setStrokeJoin(Paint.Join.ROUND);
        p.setColor(color);
        return p;
    }

    private static Paint fillPaint(int color) {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setStyle(Paint.Style.FILL);
        p.setColor(color);
        return p;
    }

    private static Path makeStar(float cx, float cy, float outerR, float innerR, int points) {
        Path path = new Path();
        for (int i = 0; i < points * 2; ++i) {
            double r = (i % 2 == 0) ? outerR : innerR;
            double a = -Math.PI / 2.0 + i * Math.PI / points;
            float x = cx + (float) (Math.cos(a) * r);
            float y = cy + (float) (Math.sin(a) * r);
            if (i == 0) path.moveTo(x, y);
            else path.lineTo(x, y);
        }
        path.close();
        return path;
    }
}
