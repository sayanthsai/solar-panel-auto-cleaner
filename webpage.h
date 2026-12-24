// Web page shown by the ESP32
#pragma once
#include <Arduino.h>

const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Solar Panel Cleaner</title>
<style>
@import url('https://fonts.googleapis.com/css2?family=Poppins:wght@400;600;700&display=swap');
* {margin: 0;padding: 0;box-sizing: border-box;}
body {
  font-family: 'Poppins', sans-serif;
  background: linear-gradient(135deg, #FF9D00 0%, #FFD500 50%, #FFA500 100%);
  min-height: 100vh;
  padding: 20px;
}
.container {max-width: 550px;margin: auto;}
h1 {text-align: center;margin-bottom: 30px;font-size: 32px;color: #fff;text-shadow: 3px 3px 6px rgba(0,0,0,0.3);}
.sun-icon {
  font-size: 48px;
  text-align: center;
  margin-bottom: 10px;
  animation: rotateSun 20s linear infinite;
  color: #FFE500;
  text-shadow: 0 0 20px rgba(255,229,0,0.8);
}
.sun-icon::before {
  content: '\2600';
}
@keyframes rotateSun {from {transform: rotate(0deg);}to {transform: rotate(360deg);}}
.card {
  background: rgba(255,255,255,0.95);
  border-radius: 25px;
  padding: 25px;
  margin-bottom: 20px;
  box-shadow: 0 10px 40px rgba(0,0,0,0.2);
}
.sensor-grid {display: grid;grid-template-columns: 1fr 1fr;gap: 20px;}
.sensor-box {
  background: linear-gradient(135deg, #FFE082 0%, #FFD54F 100%);
  border-radius: 20px;
  padding: 20px;
  text-align: center;
  box-shadow: 0 5px 15px rgba(255,193,7,0.3);
}
.sensor-label {font-size: 14px;color: #F57C00;font-weight: 600;margin-bottom: 10px;text-transform: uppercase;}
.sensor-label::before {
  font-size: 18px;
  margin-right: 5px;
}
.voltage-label::before {content: '\26A1';}
.light-label::before {content: '\2600';}
.sensor-value {font-size: 42px;font-weight: 700;color: #E65100;line-height: 1;}
.sensor-unit {font-size: 16px;color: #F57C00;margin-top: 8px;font-weight: 600;}
.status-box {
  background: linear-gradient(135deg, #FFF3E0 0%, #FFE0B2 100%);
  border-radius: 18px;
  padding: 18px;
  margin-bottom: 12px;
  border-left: 5px solid #FF9800;
}
.status-label {font-size: 13px;color: #E65100;font-weight: 600;margin-bottom: 8px;text-transform: uppercase;}
.motor-label::before {content: '\25B2 '; color: #42A5F5;}
.pump-label::before {content: '\25CF '; color: #2196F3;}
.status-value {font-size: 20px;font-weight: 700;color: #BF360C;display: flex;align-items: center;}
.controls {display: grid;grid-template-columns: 1fr 1fr;gap: 15px;}
.btn {
  padding: 18px;
  border: none;
  border-radius: 18px;
  font-size: 16px;
  font-weight: 700;
  cursor: pointer;
  box-shadow: 0 6px 20px rgba(0,0,0,0.15);
  text-transform: uppercase;
  color: #fff;
  transition: transform 0.1s;
}
.btn:active {transform: scale(0.95);}
.btn::before {
  margin-right: 8px;
  font-size: 18px;
}
.btn-home {background: linear-gradient(135deg, #42A5F5, #1E88E5);}
.btn-home::before {content: '\25B2';}
.btn-stop {background: linear-gradient(135deg, #EF5350, #E53935);}
.btn-stop::before {content: '\25A0';}
.btn-spray {background: linear-gradient(135deg, #AB47BC, #8E24AA);}
.btn-spray::before {content: '\25CF';}
.btn-check {background: linear-gradient(135deg, #66BB6A, #43A047);}
.btn-check::before {content: '\2713';}
.indicator {
  display: inline-block;
  width: 12px;
  height: 12px;
  border-radius: 50%;
  margin-right: 10px;
  animation: pulse 2s infinite;
}
.indicator.green {background: #4CAF50;}
.indicator.red {background: #F44336;}
.indicator.yellow {background: #FFC107;}
.indicator.blue {background: #2196F3;}
@keyframes pulse {0%, 100% {opacity: 1;}50% {opacity: 0.6;}}
.footer {text-align: center;margin-top: 30px;color: rgba(255,255,255,0.9);font-size: 13px;font-weight: 600;}
.limit-status {background: rgba(255,255,255,0.3);padding: 12px 20px;border-radius: 15px;margin-bottom: 10px;}
.cycle-info {background: rgba(255,255,255,0.3);padding: 12px 20px;border-radius: 15px;margin-top: 10px;font-weight: 600;}
</style>
</head>
<body>
<div class="container">
  <div class="sun-icon"></div>
  <h1>Solar Panel Cleaner</h1>

  <div class="card">
    <div class="sensor-grid">
      <div class="sensor-box">
        <div class="sensor-label voltage-label">Voltage</div>
        <div class="sensor-value" id="voltage">--</div>
        <div class="sensor-unit">Volts</div>
      </div>
      <div class="sensor-box">
        <div class="sensor-label light-label">Light</div>
        <div class="sensor-value" id="light">--</div>
        <div class="sensor-unit">Percent</div>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="status-box">
      <div class="status-label">System Status</div>
      <div class="status-value">
        <span class="indicator green" id="ind-sys"></span>
        <span id="status">--</span>
      </div>
    </div>
    <div class="status-box">
      <div class="status-label motor-label">Left Motor</div>
      <div class="status-value">
        <span class="indicator blue" id="ind-m1"></span>
        <span id="motor1">--</span>
      </div>
    </div>
    <div class="status-box">
      <div class="status-label motor-label">Right Motor</div>
      <div class="status-value">
        <span class="indicator blue" id="ind-m2"></span>
        <span id="motor2">--</span>
      </div>
    </div>
    <div class="status-box">
      <div class="status-label pump-label">Water Pump</div>
      <div class="status-value">
        <span class="indicator yellow" id="ind-pump"></span>
        <span id="pump">--</span>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="controls">
      <button class="btn btn-home" onclick="home()">Home</button>
      <button class="btn btn-stop" onclick="stop()">Stop</button>
      <button class="btn btn-spray" onclick="spray()">Pump</button>
      <button class="btn btn-check" onclick="check()">Check</button>
    </div>
  </div>

  <div class="footer">
    <div class="limit-status" id="limits">Position: --</div>
    <div class="cycle-info" id="cycle">Cycle: --</div>
  </div>
</div>

<script>
function home(){fetch('/home');}
function stop(){fetch('/stop');}
function spray(){fetch('/spray');}
function check(){fetch('/check');}

function updateIndicator(id, status) {
  const ind = document.getElementById(id);
  ind.className = 'indicator';
  if (status.includes('Down') || status.includes('Active') || status.includes('Cleaning') || status.includes('Spraying')) {
    ind.className = 'indicator green';
  } else if (status.includes('Up')) {
    ind.className = 'indicator blue';
  } else if (status.includes('Stopped') || status.includes('Off')) {
    ind.className = 'indicator red';
  } else {
    ind.className = 'indicator yellow';
  }
}

setInterval(() => {
  fetch('/data')
    .then(r => r.json())
    .then(d => {
      document.getElementById('voltage').innerText = d.voltage;
      document.getElementById('light').innerText = d.light;
      document.getElementById('status').innerText = d.status;
      document.getElementById('motor1').innerText = d.motor1;
      document.getElementById('motor2').innerText = d.motor2;
      document.getElementById('pump').innerText = d.pump;
      
      var pos = 'Position: ';
      if(d.limit1) pos += 'TOP';
      else if(d.limit2) pos += 'BOTTOM';
      else pos += 'MIDDLE';
      document.getElementById('limits').innerText = pos;
      
      document.getElementById('cycle').innerText = 'Cycle: ' + d.cycle + '/3';

      updateIndicator('ind-sys', d.status);
      updateIndicator('ind-m1', d.motor1);
      updateIndicator('ind-m2', d.motor2);
      updateIndicator('ind-pump', d.pump);
    });
}, 1000);
</script>
</body>
</html>
)rawliteral";
