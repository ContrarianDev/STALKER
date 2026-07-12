#include <WiFi.h>
#include <ESPAsyncWebServer.h>  // Handles BOTH the Web Portal AND the WebSockets thread-safely

const char* ssid = "Human_Tracking_Radar";
const char* password = "password123";

AsyncWebServer server(80);       
AsyncWebSocket ws("/ws");        

HardwareSerial RadarSerial(1); 

#define RADAR_RX 4
#define RADAR_TX 5
#define STATUS_LED 7  

uint8_t frameBuffer[64];
int bufferIndex = 0;
unsigned long lastPrintTime = 0;
unsigned long totalFramesReceived = 0;

unsigned long lastLEDCheck = 0;
unsigned long ledTurnOffTime = 0;
bool isLedActive = false;

// --- EMBEDDED S.T.A.L.K.E.R. HUD WITH CRT OVERLAYS & REACTIVE FREQUENCY TONE ---
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
    <title>S.T.A.L.K.E.R.</title>
    <style>
        * { box-sizing: border-box; margin: 0; padding: 0; }
        body { 
            background: #050505; 
            color: #00ff66; 
            font-family: 'Courier New', monospace; 
            display: flex; flex-direction: column; justify-content: space-between; align-items: center;
            height: 100vh; width: 100vw; overflow: hidden; padding: 20px;
            position: relative;
        }
        h2 { font-size: clamp(1.1rem, 1.8vw, 1.5rem); letter-spacing: 2px; text-transform: uppercase; text-shadow: 0 0 10px rgba(0, 255, 102, 0.6); margin-bottom: 2px; flex-shrink: 0; text-align: center; }
        
        .hud-container { 
            width: 100%; 
            flex-grow: 1; 
            display: flex; 
            justify-content: center; 
            align-items: flex-end; 
            position: relative; 
            max-height: calc(100vh - 150px); 
            overflow: hidden;
        }
        
        canvas { 
            background: radial-gradient(circle at bottom center, #001505 0%, #000000 85%); 
            border-bottom: 2px solid #00ff66; 
            width: 100%; 
            height: 100%; 
        }

        .crt-overlay {
            position: absolute; top: 0; left: 0; width: 100%; height: 100%;
            background: linear-gradient(rgba(18, 16, 16, 0) 50%, rgba(0, 0, 0, 0.25) 50%), linear-gradient(90deg, rgba(255, 0, 0, 0.06), rgba(0, 255, 0, 0.02), rgba(0, 0, 255, 0.06));
            background-size: 100% 4px, 6px 100%;
            z-index: 5;
            pointer-events: none;
        }
        
        #audio-init-btn {
            position: absolute; top: 15px; left: 20px;
            background: rgba(0, 30, 10, 0.8); color: #00ff66; border: 1px solid #00ff66;
            padding: 6px 12px; font-family: 'Courier New', monospace; font-size: 0.85rem;
            cursor: pointer; font-weight: bold; border-radius: 4px; z-index: 15;
            box-shadow: 0 0 8px rgba(0,255,102,0.3);
        }
        #audio-init-btn.active { background: #004411; color: #ffffff; border-color: #ffffff; }
        
        #alert-box {
            position: absolute;
            top: 20px;
            left: 50%;
            transform: translateX(-50%);
            width: 90%;
            max-width: 600px;
            padding: 12px;
            text-align: center;
            font-weight: bold;
            font-size: 1.2rem;
            letter-spacing: 2px;
            border: 2px solid #00ff66;
            background: rgba(5, 5, 5, 0.95);
            border-radius: 4px;
            visibility: hidden;
            z-index: 10;
            box-shadow: 0 4px 15px rgba(0,0,0,0.6);
        }
        .flash-yellow { border-color: #ffff00 !important; color: #ffff00 !important; animation: alert-flash 0.8s infinite alternate; }
        .flash-orange { border-color: #ff9900 !important; color: #ff9900 !important; animation: alert-flash 0.5s infinite alternate; }
        .flash-red { border-color: #ff1133 !important; color: #ff1133 !important; background: rgba(30, 0, 3, 0.95) !important; animation: alert-flash 0.3s infinite alternate; }
        
        @keyframes alert-flash {
            0% { opacity: 0.3; box-shadow: 0 0 5px currentColor; }
            100% { opacity: 1.0; box-shadow: 0 0 20px currentColor; }
        }

        #metrics { font-size: clamp(0.75rem, 1.3vw, 1.0rem); margin-top: 15px; flex-shrink: 0; background: rgba(0, 20, 5, 0.7); padding: 10px 20px; border-radius: 4px; border: 1px solid #00ff66; box-shadow: 0 0 15px rgba(0, 255, 102, 0.2); width: 100%; max-width: 1100px; display: grid; grid-template-columns: repeat(3, 1fr); gap: 15px; text-align: center; font-weight: bold; }
        .m-t1 { color: #ff1133; } .m-t2 { color: #00e5ff; } .m-t3 { color: #ff00ff; }
    </style>
</head>
<body>
    <button id="audio-init-btn" onclick="toggleHUD_Audio()">[UNMUTE HUD AUDIO]</button>
    <h2>S.T.A.L.K.E.R.</h2>
    <h2>Multi-Human Radar Scope</h2>
    <div class="hud-container">
        <div class="crt-overlay"></div>
        <div id="alert-box">PERIMETER ALERT</div>
        <canvas id="radarScope"></canvas>
    </div>
    <div id="metrics">
        <div id="t1-readout" class="m-t1">T1: STANDBY</div>
        <div id="t2-readout" class="m-t2">T2: STANDBY</div>
        <div id="t3-readout" class="m-t3">T3: STANDBY</div>
    </div>
    <script>
        const canvas = document.getElementById('radarScope'); const ctx = canvas.getContext('2d');
        const alertBox = document.getElementById('alert-box');
        const audioBtn = document.getElementById('audio-init-btn');
        const r1 = document.getElementById('t1-readout'); const r2 = document.getElementById('t2-readout'); const r3 = document.getElementById('t3-readout');
        
        function resizeCanvas() { const container = canvas.parentElement; canvas.width = container.clientWidth; canvas.height = container.clientHeight; }
        window.addEventListener('resize', resizeCanvas); resizeCanvas();
        
        const targetConfig = {
            t1: { x: null, y: null, speed: 0, active: false, color: '#ff1133', history: [], readout: r1, label: 'T1' },
            t2: { x: null, y: null, speed: 0, active: false, color: '#00e5ff', history: [], readout: r2, label: 'T2' },
            t3: { x: null, y: null, speed: 0, active: false, color: '#ff00ff', history: [], readout: r3, label: 'T3' }
        };
        
        const MAX_GHOST_POINTS = 12;
        let sweepAngle = Math.PI; let sweepDirection = 1; const SWEEP_SPEED = 0.015;
        let criticalClosestDistance = null;

        // --- Core Continuous Tracking Synth Tone System Architecture ---
        let audioCtx = null;
        let mainOsc = null;
        let mainGain = null;
        let audioEnabled = false;
        
        function toggleHUD_Audio() {
            if (!audioCtx) {
                // Initial creation upon direct user gesture payload
                audioCtx = new (window.AudioContext || window.webkitAudioContext)();
                
                mainOsc = audioCtx.createOscillator();
                mainGain = audioCtx.createGain();
                
                mainOsc.type = "triangle"; // Raw retro synth waveform signature
                mainOsc.frequency.setValueAtTime(110, audioCtx.currentTime); // Base idle tone frequency
                
                mainGain.gain.setValueAtTime(0.0, audioCtx.currentTime); // Silent setup baseline
                
                mainOsc.connect(mainGain);
                mainGain.connect(audioCtx.destination);
                mainOsc.start();
                
                audioEnabled = true;
                audioBtn.innerText = "HUD AUDIO ONLINE";
                audioBtn.className = "active";
                runAudioModulationLoop();
                return;
            }
            
            if (audioEnabled) {
                audioCtx.suspend();
                audioEnabled = false;
                audioBtn.innerText = "[HUD AUDIO MUTED]";
                audioBtn.className = "";
            } else {
                audioCtx.resume();
                audioEnabled = true;
                audioBtn.innerText = "HUD AUDIO ONLINE";
                audioBtn.className = "active";
            }
        }

        function runAudioModulationLoop() {
            if (!audioCtx || !audioEnabled) {
                setTimeout(runAudioModulationLoop, 50);
                return;
            }
            
            const now = audioCtx.currentTime;
            
            if (criticalClosestDistance === null) {
                // If there's no track active in the space, drop volume cleanly to silent zero
                mainGain.gain.setTargetAtTime(0.0, now, 0.1);
                mainOsc.frequency.setTargetAtTime(110, now, 0.2);
            } else {
                // Calculate position relative to maximum operational sweep depth (5.5 meters max)
                let distanceMeters = Math.max(0, Math.min(5.5, criticalClosestDistance / 1000));
                
                // Inverse distance mapping conversion formula
                // At 5.5m -> factor is 0 (Low, quiet pitch). At 0.0m -> factor is 1 (Max pitch and crispness)
                let threatFactor = 1.0 - (distanceMeters / 5.5);
                
                // Pitch: Scales smoothly from 110Hz up to 580Hz
                let targetHz = 110 + (threatFactor * 470);
                
                // Volume: Ramps up dynamically as proximity narrows
                let targetVolume = 0.04 + (threatFactor * 0.26);
                
                mainOsc.frequency.setTargetAtTime(targetHz, now, 0.06);
                mainGain.gain.setTargetAtTime(targetVolume, now, 0.04);
            }
            
            setTimeout(runAudioModulationLoop, 30);
        }
        
        const ws = new WebSocket('ws://' + window.location.hostname + '/ws');
        
        ws.onopen = function() { r1.innerHTML = "T1: LINKED"; r2.innerHTML = "T2: LINKED"; r3.innerHTML = "T3: LINKED"; };
        ws.onerror = function() { r1.innerHTML = "LINK ERROR"; };
        ws.onclose = function() { r1.innerHTML = "DISCONNECTED"; };
        
        ws.onmessage = function(event) {
            try {
                const data = JSON.parse(event.data);
                criticalClosestDistance = null; 
                
                ['t1', 't2', 't3'].forEach(key => {
                    const t = targetConfig[key];
                    const rawX = Number(data[key].x); const rawY = Number(data[key].y); const rawSpeed = Number(data[key].speed);
                    
                    if (rawX < -30000 || rawY < -30000 || (rawX === 0 && rawY === 0)) {
                        t.active = false; t.x = null; t.y = null;
                        t.readout.innerHTML = `${t.label}: NO TRACK`;
                        if(t.history.length > 0) t.history.shift(); 
                    } else {
                        t.active = true; t.x = rawX; t.y = rawY; t.speed = (Math.abs(rawSpeed) * 0.00223694).toFixed(1);
                        const distanceMm = Math.sqrt(rawX*rawX + rawY*rawY);
                        t.readout.innerHTML = `${t.label} LOCK // R: ${(distanceMm/1000).toFixed(2)}m | V: ${t.speed} mph`;
                        
                        t.history.push({ x: rawX, y: rawY });
                        if (t.history.length > MAX_GHOST_POINTS) t.history.shift();
                        
                        if (criticalClosestDistance === null || distanceMm < criticalClosestDistance) {
                            criticalClosestDistance = distanceMm;
                        }
                    }
                });
            } catch (e) { r1.innerHTML = "Parse Error"; }
        };
        
        function updateRadarFrame() {
            ctx.shadowBlur = 0; ctx.fillStyle = 'rgba(8, 8, 8, 0.07)'; ctx.fillRect(0, 0, canvas.width, canvas.height);
            const centerX = canvas.width / 2; const centerY = canvas.height; const maxRadarRangeMm = 5500; const pixelRatioPerMm = Math.min(canvas.width / 2, canvas.height) / maxRadarRangeMm;
            const labelSize = Math.max(11, Math.round(canvas.height * 0.025)); ctx.font = `bold ${labelSize}px 'Courier New', monospace`;
            
            alertBox.className = ""; alertBox.style.visibility = "hidden";
            if (criticalClosestDistance !== null) {
                ctx.save();
                if (criticalClosestDistance <= 1000) {
                    alertBox.innerText = "CRITICAL BREACH // ZONE 1 COMPROMISED (<1M)"; alertBox.className = "flash-red"; alertBox.style.visibility = "visible";
                    ctx.fillStyle = 'rgba(255, 17, 51, 0.16)'; ctx.beginPath(); ctx.moveTo(centerX, centerY); ctx.arc(centerX, centerY, 1000 * pixelRatioPerMm, Math.PI, 0); ctx.closePath(); ctx.fill();
                } else if (criticalClosestDistance <= 2000) {
                    alertBox.innerText = "WARNING // PERIMETER INTRUSION ZONE 2 (<2M)"; alertBox.className = "flash-orange"; alertBox.style.visibility = "visible";
                    ctx.fillStyle = 'rgba(255, 145, 0, 0.12)'; ctx.beginPath(); ctx.moveTo(centerX, centerY); ctx.arc(centerX, centerY, 2000 * pixelRatioPerMm, Math.PI, 0); ctx.closePath(); ctx.fill();
                } else if (criticalClosestDistance <= 3000) {
                    alertBox.innerText = "NOTICE // TARGET DETECTED ZONE 3 (<3M)"; alertBox.className = "flash-yellow"; alertBox.style.visibility = "visible";
                    ctx.fillStyle = 'rgba(240, 240, 0, 0.08)'; ctx.beginPath(); ctx.moveTo(centerX, centerY); ctx.arc(centerX, centerY, 3000 * pixelRatioPerMm, Math.PI, 0); ctx.closePath(); ctx.fill();
                }
                ctx.restore();
            }

            const targetAngles = [0, 30, 60, 90, 120, 150, 180];
            targetAngles.forEach(deg => {
                const radAngle = (180 - deg) * Math.PI / 180;
                ctx.lineWidth = 1; ctx.strokeStyle = 'rgba(0, 255, 102, 0.08)';
                ctx.beginPath(); ctx.moveTo(centerX, centerY); ctx.lineTo(centerX + (5200 * pixelRatioPerMm) * Math.cos(radAngle), centerY - (5200 * pixelRatioPerMm) * Math.sin(radAngle)); ctx.stroke();
                
                ctx.fillStyle = '#ffffff'; ctx.textAlign = 'center';
                if (deg === 0 || deg === 180) {
                    ctx.textBaseline = 'bottom';
                    ctx.fillText((180 - deg) + String.fromCharCode(176), centerX + (5350 * pixelRatioPerMm) * Math.cos(radAngle), centerY - (5350 * pixelRatioPerMm) * Math.sin(radAngle) - 6);
                } else {
                    ctx.textBaseline = 'middle';
                    ctx.fillText((180 - deg) + String.fromCharCode(176), centerX + (5350 * pixelRatioPerMm) * Math.cos(radAngle), centerY - (5350 * pixelRatioPerMm) * Math.sin(radAngle));
                }
            });
            for(let meter = 1; meter <= 5; meter++) {
                let r = (meter * 1000) * pixelRatioPerMm; ctx.strokeStyle = 'rgba(0, 255, 102, 0.15)'; ctx.beginPath(); ctx.arc(centerX, centerY, r, Math.PI, 0); ctx.stroke();
                ctx.fillStyle = '#ffffff'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.fillText(`${meter}m`, centerX, centerY - r + 12);
            }
            
            let maxRadius = 5200 * pixelRatioPerMm; ctx.save(); ctx.beginPath(); ctx.moveTo(centerX, centerY); const trailAngleWidth = 0.25 * sweepDirection; ctx.arc(centerX, centerY, maxRadius, sweepAngle - trailAngleWidth, sweepAngle); ctx.closePath();
            let sweepGrad = ctx.createRadialGradient(centerX, centerY, 10, centerX, centerY, maxRadius); sweepGrad.addColorStop(0, 'rgba(0, 255, 102, 0.25)'); sweepGrad.addColorStop(1, 'rgba(0, 255, 102, 0.0)'); ctx.fillStyle = sweepGrad; ctx.fill(); ctx.restore();
            let lineX = centerX + maxRadius * Math.cos(sweepAngle); let lineY = centerY + maxRadius * Math.sin(sweepAngle); ctx.strokeStyle = 'rgba(0, 255, 102, 0.6)'; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(centerX, centerY); ctx.lineTo(lineX, lineY); ctx.stroke();
            sweepAngle += (SWEEP_SPEED * sweepDirection); if (sweepAngle < Math.PI) { sweepAngle = Math.PI; sweepDirection = 1; } else if (sweepAngle > 2 * Math.PI) { sweepAngle = 2 * Math.PI; sweepDirection = -1; }
            
            ctx.fillStyle = '#00ff66'; ctx.fillRect(centerX - 5, centerY - 5, 10, 5);
            
            ['t1', 't2', 't3'].forEach(key => {
                const t = targetConfig[key];
                if (t.history.length > 1) {
                    ctx.save(); ctx.lineWidth = 3; ctx.lineCap = 'round'; ctx.lineJoin = 'round';
                    for (let i = 1; i < t.history.length; i++) {
                        const pt1 = t.history[i - 1]; const pt2 = t.history[i];
                        const cx1 = centerX + (pt1.x * pixelRatioPerMm); const cy1 = centerY - (pt1.y * pixelRatioPerMm);
                        const cx2 = centerX + (pt2.x * pixelRatioPerMm); const cy2 = centerY - (pt2.y * pixelRatioPerMm);
                        ctx.globalAlpha = (i / t.history.length) * 0.4;
                        ctx.strokeStyle = t.color;
                        ctx.beginPath(); ctx.moveTo(cx1, cy1); ctx.lineTo(cx2, cy2); ctx.stroke();
                    }
                    ctx.restore();
                }
                
                if (t.active && t.x !== null && t.y !== null) {
                    let canvasX = centerX + (t.x * pixelRatioPerMm); let canvasY = centerY - (t.y * pixelRatioPerMm); const blipRadius = Math.max(7, Math.round(canvas.height * 0.02));
                    canvasX = Math.max(blipRadius, Math.min(canvas.width - blipRadius, canvasX)); canvasY = Math.max(blipRadius, Math.min(canvas.height - blipRadius, canvasY));
                    
                    ctx.save();
                    ctx.shadowBlur = 18; ctx.shadowColor = t.color;
                    ctx.fillStyle = t.color; ctx.beginPath(); ctx.arc(canvasX, canvasY, blipRadius, 0, 2 * Math.PI); ctx.fill();
                    ctx.restore();
                }
            });
            
            requestAnimationFrame(updateRadarFrame);
        }
        requestAnimationFrame(updateRadarFrame);
    </script>
</body>
</html>
)rawliteral";

void setup() {
    Serial.begin(115200);
    delay(2000);
    Serial.println("\n--- S.T.A.L.K.E.R. MULTI-TARGET VALIDATION ACTIVE ---");

    pinMode(STATUS_LED, OUTPUT);
    digitalWrite(STATUS_LED, LOW); 

    for(int i = 0; i < 5; i++) {
        digitalWrite(STATUS_LED, HIGH); delay(80);
        digitalWrite(STATUS_LED, LOW); delay(80);
    }

    WiFi.mode(WIFI_AP);
    WiFi.softAP(ssid, password);
    delay(100);
    Serial.print("Broadcast Server Active: http://"); Serial.println(WiFi.softAPIP());
    
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
        request->send(200, "text/html", index_html);
    });
    
    server.addHandler(&ws);
    server.begin();
    
    RadarSerial.begin(256000, SERIAL_8N1, RADAR_RX, RADAR_TX);
}

void loop() {
    if (millis() % 2000 == 0) {
        ws.cleanupClients();
    }
    
    unsigned long currentMillis = millis();

    if (currentMillis - lastLEDCheck >= 4000) {
        digitalWrite(STATUS_LED, HIGH); isLedActive = true;
        ledTurnOffTime = currentMillis + 150; lastLEDCheck = currentMillis;
    }
    if (isLedActive && currentMillis >= ledTurnOffTime) {
        digitalWrite(STATUS_LED, LOW); isLedActive = false;
    }

    int bytesProcessed = 0;
    while (RadarSerial.available() && bytesProcessed < 200) {
        uint8_t b = RadarSerial.read(); bytesProcessed++;
        
        if (bufferIndex == 0 && b == 0xAA) frameBuffer[bufferIndex++] = b;
        else if (bufferIndex == 1 && b == 0xFF) frameBuffer[bufferIndex++] = b;
        else if (bufferIndex == 2 && b == 0x03) frameBuffer[bufferIndex++] = b;
        else if (bufferIndex == 3 && b == 0x00) frameBuffer[bufferIndex++] = b;
        else if (bufferIndex >= 4) {
            frameBuffer[bufferIndex++] = b;
            
            if (bufferIndex >= 30) { 
                if (frameBuffer[28] == 0x55 && frameBuffer[29] == 0xCC) {
                    totalFramesReceived++;
                    
                    // --- TARGET 1 EXTRACTION CORE ---
                    int16_t t1_X = -32000; int16_t t1_Y = -32000; int16_t t1_S = 0;
                    if (frameBuffer[4] != 0 || frameBuffer[6] != 0) {
                        t1_X = (int16_t)(((frameBuffer[5] & 0x7F) << 8) | frameBuffer[4]);
                        if ((frameBuffer[5] & 0x80) == 0) t1_X = -t1_X;
                        t1_Y = (int16_t)(((frameBuffer[7] & 0x7F) << 8) | frameBuffer[6]);
                        if ((frameBuffer[7] & 0x80) == 0) t1_Y = -t1_Y;
                        t1_S = (int16_t)(((frameBuffer[9] & 0x7F) << 8) | frameBuffer[8]);
                        if ((frameBuffer[9] & 0x80) == 0) t1_S = -t1_S;
                    }

                    // --- TARGET 2 VALIDATION ENGINE ---
                    int16_t t2_X = -32000; int16_t t2_Y = -32000; int16_t t2_S = 0;
                    bool t2_valid = (frameBuffer[10] != 0 || frameBuffer[12] != 0) && (frameBuffer[14] != 0x00);
                    if (t2_valid) {
                        t2_X = (int16_t)(((frameBuffer[11] & 0x7F) << 8) | frameBuffer[10]);
                        if ((frameBuffer[11] & 0x80) == 0) t2_X = -t2_X;
                        t2_Y = (int16_t)(((frameBuffer[13] & 0x7F) << 8) | frameBuffer[12]);
                        if ((frameBuffer[13] & 0x80) == 0) t2_Y = -t2_Y;
                        t2_S = (int16_t)(((frameBuffer[15] & 0x7F) << 8) | frameBuffer[14]);
                        if ((frameBuffer[15] & 0x80) == 0) t2_S = -t2_S;
                    }

                    // --- TARGET 3 VALIDATION ENGINE ---
                    int16_t t3_X = -32000; int16_t t3_Y = -32000; int16_t t3_S = 0;
                    bool t3_valid = (frameBuffer[16] != 0 || frameBuffer[18] != 0) && (frameBuffer[20] != 0x00);
                    if (t3_valid) {
                        t3_X = (int16_t)(((frameBuffer[17] & 0x7F) << 8) | frameBuffer[16]);
                        if ((frameBuffer[17] & 0x80) == 0) t3_X = -t3_X;
                        t3_Y = (int16_t)(((frameBuffer[19] & 0x7F) << 8) | frameBuffer[18]);
                        if ((frameBuffer[19] & 0x80) == 0) t3_Y = -t3_Y;
                        t3_S = (int16_t)(((frameBuffer[21] & 0x7F) << 8) | frameBuffer[20]);
                        if ((frameBuffer[21] & 0x80) == 0) t3_S = -t3_S;
                    }
                    
                    String json = "{\"t1\":{\"x\":" + String(t1_X) + ",\"y\":" + String(t1_Y) + ",\"speed\":" + String(t1_S) + "},"
                                   "\"t2\":{\"x\":" + String(t2_X) + ",\"y\":" + String(t2_Y) + ",\"speed\":" + String(t2_S) + "},"
                                   "\"t3\":{\"x\":" + String(t3_X) + ",\"y\":" + String(t3_Y) + ",\"speed\":" + String(t3_S) + "}}";
                    ws.textAll(json);
                }
                bufferIndex = 0; 
            }
        } else {
            bufferIndex = 0; 
        }
    }

    if (currentMillis - lastPrintTime > 3000) {
        Serial.print("Operational Nominal. Frames processed: "); Serial.println(totalFramesReceived);
        lastPrintTime = currentMillis;
    }
    delay(1); 
}