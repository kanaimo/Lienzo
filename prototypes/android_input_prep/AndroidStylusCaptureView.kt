package com.provisional.stylusprobe

import android.content.Context
import android.view.InputDevice
import android.view.MotionEvent
import android.view.View
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

/**
 * ESTRUCTURA PREPARATORIA — NO COMPILADA NI VALIDADA EN HARDWARE ANDROID REAL.
 * Captura MotionEvent nativo incluyendo muestras históricas (getHistorySize)
 * y consulta los rangos reales de InputDevice.MotionRange antes de enviar por JNI a C++.
 */
class AndroidStylusCaptureView(context: Context) : View(context) {

    external fun nativeOnStylusSample(
        action: Int,
        toolType: Int,
        deviceId: Int,
        eventTimeNs: Long,
        x: Float,
        y: Float,
        hasPressure: Boolean,
        pressure: Float,
        hasTilt: Boolean,
        tiltRad: Float,
        hasOrientation: Boolean,
        orientationRad: Float,
        hasHoverDist: Boolean,
        hoverDistance: Float,
        buttonState: Int,
        isHistorical: Boolean,
        coalescedCount: Int
    )

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        return dispatchStylusMotion(event) || super.onGenericMotionEvent(event)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        return dispatchStylusMotion(event) || super.onTouchEvent(event)
    }

    private fun dispatchStylusMotion(event: MotionEvent): Boolean {
        val pointerIndex = event.actionIndex
        val toolType = event.getToolType(pointerIndex)
        if (toolType != MotionEvent.TOOL_TYPE_STYLUS && toolType != MotionEvent.TOOL_TYPE_ERASER) {
            return false // Permitir que dedos/palma sigan su ruta o rechazo de palma
        }

        val dev = event.device
        val hasPressure = dev?.getMotionRange(MotionEvent.AXIS_PRESSURE, event.source) != null
        val hasTilt = dev?.getMotionRange(MotionEvent.AXIS_TILT, event.source) != null
        val hasOrient = dev?.getMotionRange(MotionEvent.AXIS_ORIENTATION, event.source) != null
        val hasDist = dev?.getMotionRange(MotionEvent.AXIS_DISTANCE, event.source) != null

        val action = event.actionMasked
        val historySize = event.historySize
        val totalSamples = historySize + 1

        // 1. Desempaquetar primero todas las muestras históricas en orden cronológico
        for (h in 0 until historySize) {
            nativeOnStylusSample(
                action,
                toolType,
                event.deviceId,
                event.getHistoricalEventTime(h) * 1_000_000L,
                event.getHistoricalX(0, h),
                event.getHistoricalY(0, h),
                hasPressure,
                if (hasPressure) event.getHistoricalPressure(0, h) else 0f,
                hasTilt,
                if (hasTilt) event.getHistoricalAxisValue(MotionEvent.AXIS_TILT, 0, h) else 0f,
                hasOrient,
                if (hasOrient) event.getHistoricalAxisValue(MotionEvent.AXIS_ORIENTATION, 0, h) else 0f,
                hasDist,
                if (hasDist) event.getHistoricalAxisValue(MotionEvent.AXIS_DISTANCE, 0, h) else 0f,
                event.buttonState,
                true,
                totalSamples
            )
        }

        // 2. Muestra actual
        nativeOnStylusSample(
            action,
            toolType,
            event.deviceId,
            event.eventTime * 1_000_000L,
            event.x,
            event.y,
            hasPressure,
            if (hasPressure) event.pressure else 0f,
            hasTilt,
            if (hasTilt) event.getAxisValue(MotionEvent.AXIS_TILT) else 0f,
            hasOrient,
            if (hasOrient) event.getAxisValue(MotionEvent.AXIS_ORIENTATION) else 0f,
            hasDist,
            if (hasDist) event.getAxisValue(MotionEvent.AXIS_DISTANCE) else 0f,
            event.buttonState,
            false,
            totalSamples
        )

        return true
    }
}
