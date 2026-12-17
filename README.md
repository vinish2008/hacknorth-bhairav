# hacknorth-bhairav
Pre- &amp; post-disaster rescue drone system using ESP32-CAM, LoRa mesh links, and edge AI (TinyML 1D-CNN) for offline survivor detection via LD2410 mmWave radar, audio, PIR, and gas sensors, plus real-time hazard monitoring
# VAJRA-IoT: Dual-Stage Disaster Monitoring & Rescue System

An offline-first disaster management and rescue-support platform combining early multi-hazard warning nodes with intelligent post-disaster search and human-presence investigation.

## Overview
- **Pre-Disaster Module:** Continuous edge monitoring for fire, flood, and landslide hazards using RG316 coaxial-shielded sensor wiring, local threshold checks, Sub-GHz LoRa mesh links, and an offline command dashboard (`192.168.4.1`).
- **Post-Disaster Module:** Virtual probe-frequency grid exploration with Dijkstra's shortest-path routing, paired with HLK-LD2410 (24 GHz mmWave radar), PIR, MQ135, MAX9814 (proposed), ESP32-CAM visual monitoring, and Sub-GHz LoRa mesh telemetry.

## Hardware & Software Stack
- **Microcontrollers & Vision:** ESP32 / ESP32-S3, ESP32-CAM
- **Sensors & Comms:** HLK-LD2410 (24 GHz mmWave), Flame, MQ-2, MQ135, Soil Moisture, MPU6050, Raindrop, Ultrasonic, PIR, MAX9814 (proposed), Sub-GHz LoRa Mesh, RG316 Coaxial Cabling
- **Edge AI & Web:** TinyML 1D-CNN, Python, Offline Local Command Dashboard

## Operational Scope
VAJRA-IoT is a decision-support prototype designed to assist rescue teams and local response operations; final human-presence confirmation requires physical verification by trained personnel.
