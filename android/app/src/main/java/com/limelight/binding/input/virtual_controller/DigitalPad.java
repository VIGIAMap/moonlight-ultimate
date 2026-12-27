/**
 * Created by Karim Mreisi.
 */

package com.limelight.binding.input.virtual_controller;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.view.MotionEvent;

import java.util.ArrayList;
import java.util.List;

public class DigitalPad extends VirtualControllerElement {
    public final static int DIGITAL_PAD_DIRECTION_NO_DIRECTION = 0;
    int direction = DIGITAL_PAD_DIRECTION_NO_DIRECTION;
    public final static int DIGITAL_PAD_DIRECTION_LEFT = 1;
    public final static int DIGITAL_PAD_DIRECTION_UP = 2;
    public final static int DIGITAL_PAD_DIRECTION_RIGHT = 4;
    public final static int DIGITAL_PAD_DIRECTION_DOWN = 8;
    List<DigitalPadListener> listeners = new ArrayList<>();

    private static final int DPAD_MARGIN = 5;

    private final Paint paint = new Paint();

    public DigitalPad(VirtualController controller, Context context) {
        super(controller, context, EID_DPAD);
    }

    public void addDigitalPadListener(DigitalPadListener listener) {
        listeners.add(listener);
    }

    @Override
    protected void onElementDraw(Canvas canvas) {
        canvas.drawColor(Color.TRANSPARENT);
        paint.setAntiAlias(true);
        float w = getWidth();
        float h = getHeight();
        float cx = w / 2f;
        float cy = h / 2f;
        float armWidth = w * 0.36f;
        float armHeight = h * 0.36f;
        float radius = Math.min(w, h) * 0.07f;
        float stroke = Math.max(1, getDefaultStrokeWidth());
        float pad = stroke * 1.6f;
        int opacity = Color.alpha(getDefaultColor());
        boolean editing = virtualController.getControllerMode() != VirtualController.ControllerMode.Active;

        // Compact cross-shaped glass D-pad. Split into hit-independent visual
        // segments so the pressed direction is legible, while touch mapping
        // below remains unchanged.
        drawSegment(canvas, new RectF(cx - armWidth / 2f, pad, cx + armWidth / 2f,
                cy + armHeight * 0.18f),
                (direction & DIGITAL_PAD_DIRECTION_UP) != 0, radius, stroke, opacity, editing);
        drawSegment(canvas, new RectF(cx - armWidth / 2f, cy - armHeight * 0.18f,
                cx + armWidth / 2f, h - pad),
                (direction & DIGITAL_PAD_DIRECTION_DOWN) != 0, radius, stroke, opacity, editing);
        drawSegment(canvas, new RectF(pad, cy - armHeight / 2f,
                cx + armWidth * 0.18f, cy + armHeight / 2f),
                (direction & DIGITAL_PAD_DIRECTION_LEFT) != 0, radius, stroke, opacity, editing);
        drawSegment(canvas, new RectF(cx - armWidth * 0.18f, cy - armHeight / 2f,
                w - pad, cy + armHeight / 2f),
                (direction & DIGITAL_PAD_DIRECTION_RIGHT) != 0, radius, stroke, opacity, editing);

        // Center hub completes the familiar cross silhouette.
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(Color.argb(Math.round(98f * opacity / 168f), 13, 23, 33));
        canvas.drawCircle(cx, cy, Math.min(armWidth, armHeight) * 0.22f, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(stroke);
        paint.setColor(getDefaultColor());
        canvas.drawCircle(cx, cy, Math.min(armWidth, armHeight) * 0.22f, paint);

        // Simple directional chevrons, scaled with opacity slider.
        float arrow = Math.min(w, h) * 0.05f;
        drawChevron(canvas, cx, cy - h * 0.31f, 0, -1, arrow,
                (direction & DIGITAL_PAD_DIRECTION_UP) != 0, opacity);
        drawChevron(canvas, cx, cy + h * 0.31f, 0, 1, arrow,
                (direction & DIGITAL_PAD_DIRECTION_DOWN) != 0, opacity);
        drawChevron(canvas, cx - w * 0.31f, cy, -1, 0, arrow,
                (direction & DIGITAL_PAD_DIRECTION_LEFT) != 0, opacity);
        drawChevron(canvas, cx + w * 0.31f, cy, 1, 0, arrow,
                (direction & DIGITAL_PAD_DIRECTION_RIGHT) != 0, opacity);
    }

    private void drawSegment(Canvas canvas, RectF bounds, boolean active, float radius,
                             float stroke, int opacity, boolean editing) {
        if (!editing) {
            // Soft outer neon halo without real-time blur overhead.
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(stroke * (active ? 2.8f : 1.9f));
            paint.setColor(Color.argb(Math.round((active ? 82f : 32f) * opacity / 168f), 53, 214, 232));
            canvas.drawRoundRect(bounds, radius, radius, paint);
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(active
                ? Color.argb(Math.round(126f * opacity / 168f), 53, 214, 232)
                : Color.argb(Math.round(92f * opacity / 168f), 13, 23, 33));
        canvas.drawRoundRect(bounds, radius, radius, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(active ? stroke * 1.35f : stroke);
        paint.setColor(active ? pressedColor : getDefaultColor());
        canvas.drawRoundRect(bounds, radius, radius, paint);
    }

    private void drawChevron(Canvas canvas, float cx, float cy, int directionX,
                             int directionY, float size, boolean active, int opacity) {
        float half = size / 2f;
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Math.max(1, getDefaultStrokeWidth() * 0.78f));
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeJoin(Paint.Join.ROUND);
        int alpha = Math.max(0, Math.min(255, Math.round((active ? 255f : 225f) * opacity / 168f)));
        paint.setColor(active
                ? Color.argb(alpha, 234, 242, 248)
                : Color.argb(alpha, 226, 238, 248));
        if (directionY != 0) {
            float tipY = cy + directionY * half;
            float baseY = cy - directionY * half;
            canvas.drawLine(cx - half, baseY, cx, tipY, paint);
            canvas.drawLine(cx, tipY, cx + half, baseY, paint);
        }
        else {
            float tipX = cx + directionX * half;
            float baseX = cx - directionX * half;
            canvas.drawLine(baseX, cy - half, tipX, cy, paint);
            canvas.drawLine(tipX, cy, baseX, cy + half, paint);
        }
    }

    private void newDirectionCallback(int direction) {
        _DBG("direction: " + direction);

        // notify listeners
        for (DigitalPadListener listener : listeners) {
            listener.onDirectionChange(direction);
        }
    }

    @Override
    public boolean onElementTouchEvent(MotionEvent event) {
        // get masked (not specific to a pointer) action
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_MOVE: {
                direction = 0;

                if (event.getX() < getPercent(getWidth(), 33)) {
                    direction |= DIGITAL_PAD_DIRECTION_LEFT;
                }
                if (event.getX() > getPercent(getWidth(), 66)) {
                    direction |= DIGITAL_PAD_DIRECTION_RIGHT;
                }
                if (event.getY() > getPercent(getHeight(), 66)) {
                    direction |= DIGITAL_PAD_DIRECTION_DOWN;
                }
                if (event.getY() < getPercent(getHeight(), 33)) {
                    direction |= DIGITAL_PAD_DIRECTION_UP;
                }
                newDirectionCallback(direction);
                invalidate();

                return true;
            }
            case MotionEvent.ACTION_CANCEL:
            case MotionEvent.ACTION_UP: {
                direction = 0;
                newDirectionCallback(direction);
                invalidate();

                return true;
            }
            default: {
            }
        }

        return true;
    }

    public interface DigitalPadListener {
        void onDirectionChange(int direction);
    }
}
