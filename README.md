# ETCS-i Fault Injection Study on FreeRTOS

This project reproduces failure mechanisms inspired by Toyota's Electronic Throttle Control System-intelligence (ETCS-i) using a FreeRTOS-based embedded system on an ESP32.

## Overview
The goal of this project is to study how real-time software faults propagate into safety-critical actuator behavior, even when scheduling deadlines are met.

## Platform
- ESP32-WROOM
- FreeRTOS (ESP-IDF v5.5.1)
- Fixed-priority preemptive scheduling (RMS-like)

## Task Set
| Task | Priority | Period | Function |
|-----|----------|--------|----------|
| T_HI | High | 20 ms | Throttle control loop |
| T_MED | Medium | 50 ms | Telemetry + CPU load |
| T_LO | Low | 50 ms | Background + fault injection |

## Faults Implemented
- Priority inversion
- Race condition (torn writes on shared state)
- Bit-flip corruption (SEU model)
- Task death via stack overflow

## Metrics Evaluated
- WCET and jitter
- Deadline miss ratio
- Throttle command correctness
- Time-to-failure (TTF)

## Key Insight
Correct scheduling does not guarantee safe actuation. Memory corruption and concurrency faults can silently compromise control behavior.

## How to Build
```bash
idf.py set-target esp32
idf.py build
idf.py -p COMx flash monitor


Academic Context

Developed as part of CPRE 558 – Real-Time Systems, Iowa State University.