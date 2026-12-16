#pragma once
#include <Arduino.h>

// PID z anty-windup i pochodna liczona z pomiaru (bez "kopniecia" od nastawy).
class PidController {
public:
    void begin(float kp, float ki, float kd) {
        kp_ = kp; ki_ = ki; kd_ = kd;
        reset();
    }

    void reset() {
        integral_ = 0.0f;
        lastTemp_ = NAN;
        out_ = 0.0f;
    }

    void setSetpoint(float sp) { sp_ = sp; }
    float setpoint() const { return sp_; }
    float output() const { return out_; }
    bool saturated() const { return out_ >= 99.9f; }

    // Zwraca wypelnienie 0..100 %. dt w sekundach.
    float update(float temp, float dtSeconds) {
        if (isnan(temp) || dtSeconds <= 0.0f) {
            out_ = 0.0f;
            return out_;
        }
        const float err = sp_ - temp;
        integral_ += ki_ * err * dtSeconds;

        // Skladnik calkowy sam nie moze przekroczyc zakresu wyjscia.
        if (integral_ < 0.0f) integral_ = 0.0f;
        if (integral_ > 100.0f) integral_ = 100.0f;

        float deriv = 0.0f;
        if (!isnan(lastTemp_)) deriv = -(temp - lastTemp_) / dtSeconds;
        lastTemp_ = temp;

        float out = kp_ * err + integral_ + kd_ * deriv;
        if (out > 100.0f) out = 100.0f;
        if (out < 0.0f) out = 0.0f;

        // Anty-windup: gdy wyjscie nasycone, nie dokladaj calki.
        if (out >= 100.0f && err > 0.0f) {
            integral_ -= ki_ * err * dtSeconds;
            if (integral_ < 0.0f) integral_ = 0.0f;
        }

        out_ = out;
        return out_;
    }

private:
    float kp_ = 6.0f, ki_ = 0.08f, kd_ = 40.0f;
    float sp_ = 50.0f;
    float integral_ = 0.0f;
    float lastTemp_ = NAN;
    float out_ = 0.0f;
};
