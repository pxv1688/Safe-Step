// SafeStep - Phase 3 (final): Warm caregiver dashboard + matching technical view
// "/" = caregiver view, "/tech" = technical view. Fall detection + WiFiManager.

#include <WiFi.h>
#include <WiFiManager.h>
#include <WebServer.h>
#include <MPU9250_WE.h>
#include <Wire.h>
#include <math.h>

#define MPU_ADDR 0x68
#define LED_PIN 2
MPU9250_WE myMPU = MPU9250_WE(MPU_ADDR);

float FALL_THRESHOLD = 2.0;
float MOVE_THRESHOLD = 1.25;

WebServer server(80);

float lastForce = 1.0;
int   fallsToday = 0;
int   lastConf = 0;
bool  inAlert = false;
unsigned long alertUntil = 0;
unsigned long bootTime = 0;
unsigned long lastMoveAt = 0;
unsigned long lastFallAt = 0;
bool  everMoved = false;
bool  everFell  = false;

String logTimes[8], logTitles[8], logDetails[8], logKinds[8];
int logCount = 0;

String agoText(unsigned long sinceMs) {
  unsigned long s = sinceMs / 1000;
  if (s < 60)   return String(s) + " seconds ago";
  if (s < 3600) return String(s / 60) + " minutes ago";
  return String(s / 3600) + " hours ago";
}

String clockText(unsigned long atMs) {
  unsigned long s = (atMs - bootTime) / 1000;
  char buf[20];
  sprintf(buf, "%lum %lus in", s / 60, s % 60);
  return String(buf);
}

void addEvent(String kind, String title, String detail) {
  for (int i = min(logCount, 7); i > 0; i--) {
    logTimes[i]=logTimes[i-1]; logTitles[i]=logTitles[i-1];
    logDetails[i]=logDetails[i-1]; logKinds[i]=logKinds[i-1];
  }
  logTimes[0]=clockText(millis()); logTitles[0]=title;
  logDetails[0]=detail; logKinds[0]=kind;
  if (logCount < 8) logCount++;
}

String pageHead(String title, int refresh) {
  return "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<meta http-equiv='refresh' content='" + String(refresh) + "'><title>" + title + "</title><style>"
    "*{box-sizing:border-box}"
    "body{font-family:-apple-system,Segoe UI,Roboto,sans-serif;background:#f4ede2;margin:0;padding:22px;color:#2a3b34}"
    ".wrap{max-width:520px;margin:0 auto;background:linear-gradient(168deg,#fdfaf5,#f4ede2);"
      "border:1px solid #ece2d3;border-radius:26px;padding:28px;box-shadow:0 14px 40px rgba(90,70,40,.08)}"
    ".top{display:flex;align-items:center;justify-content:space-between;margin-bottom:6px}"
    ".name{font-size:22px;font-weight:700;color:#234a3d}.tag{font-size:13px;color:#8a7d6a}"
    ".live{font-size:13px;color:#2f6b50;background:#e6f1ea;padding:7px 14px;border-radius:999px;display:flex;align-items:center;gap:7px}"
    ".dotlive{width:8px;height:8px;border-radius:50%;background:#3e8e6e;animation:br 3.5s ease-in-out infinite}"
    "@keyframes br{0%,100%{opacity:.5}50%{opacity:1}}"
    ".hero{text-align:center;padding:14px 0 6px}"
    ".big{font-size:25px;font-weight:700;margin-top:8px}.sub{font-size:14px;margin-top:2px}"
    ".tiles{display:flex;gap:12px;margin:18px 0}"
    ".tile{flex:1;background:#fff;border-radius:20px;padding:18px;border:1px solid #efe7d9}"
    ".tl{font-size:13px;color:#8a7d6a}.tv{font-size:19px;font-weight:700;color:#2a3b34;margin-top:3px}"
    ".sec{font-size:15px;font-weight:700;color:#2a3b34;margin-bottom:2px}"
    ".row{display:flex;align-items:center;gap:14px;padding:13px 16px;background:#fff;border-radius:16px;border:1px solid #efe7d9;margin-top:10px}"
    ".rdot{width:34px;height:34px;border-radius:11px;display:flex;align-items:center;justify-content:center;font-size:12px;flex:none}"
    ".rt{font-size:14px;font-weight:600}.rd{font-size:12.5px;color:#8a7d6a}.rtime{font-size:12.5px;color:#a89c88}"
    ".m{background:#fff;border-radius:18px;padding:16px 18px;border:1px solid #efe7d9}"
    ".ml{font-size:12.5px;color:#8a7d6a}.mv{font-size:24px;font-weight:700;color:#234a3d;margin-top:5px}"
    ".grid{display:grid;grid-template-columns:1fr 1fr 1fr;gap:12px;margin:16px 0}"
    ".bar{height:13px;background:#ece2d3;border-radius:7px;overflow:hidden}"
    ".note{background:#fff;border-radius:18px;padding:18px;border:1px solid #efe7d9;margin-top:18px}"
    ".link{display:block;text-align:center;margin-top:16px;font-size:13px;color:#3e8e6e;text-decoration:none}"
    ".foot{text-align:center;margin-top:16px;font-size:12px;color:#a89c88}"
    "</style></head><body><div class='wrap'>";
}

String caregiverPage() {
  bool ok = !inAlert;
  String col  = ok ? "#3e8e6e" : "#cf5a45";
  String face = ok ? "#eaf5ee" : "#fbeae5";
  String mark = ok ? "&#10003;" : "&#9888;";
  String word = ok ? "SAFE" : "ALERT";
  String wcol = ok ? "#2f6b50" : "#a5392f";
  String big  = ok ? "All is well" : "Fall detected";
  String bigC = ok ? "#234a3d" : "#a5392f";
  String sub  = ok ? "Grandma is safe and active" : "Go check on Grandma right now";
  String subC = ok ? "#6b7d70" : "#b4493f";
  float C = 2.0 * 3.14159 * 70.0;
  float off = ok ? 0.0 : C * 0.18;

  String moveStr = everMoved ? agoText(millis() - lastMoveAt) : "Waiting...";
  String fallStr = everFell  ? clockText(lastFallAt) : "None today";
  String fallC   = everFell ? "#bf5340" : "#2a3b34";

  String rows = "";
  for (int i = 0; i < logCount; i++) {
    String dc = logKinds[i]=="fall" ? "#bf5340" : logKinds[i]=="move" ? "#3e7d9e" : "#3e8e6e";
    String bc = logKinds[i]=="fall" ? "#fbeee9" : logKinds[i]=="move" ? "#eaf1f5" : "#e9f3ed";
    rows += "<div class='row'><span class='rdot' style='background:"+bc+";color:"+dc+"'>&#9679;</span>"
            "<div style='flex:1'><div class='rt'>"+logTitles[i]+"</div>"
            "<div class='rd'>"+logDetails[i]+"</div></div>"
            "<div class='rtime'>"+logTimes[i]+"</div></div>";
  }

  String h = pageHead("SafeStep", 2);
  h += "<div class='top'><div><div class='name'>SafeStep</div><div class='tag'>Watching over Grandma</div></div>"
       "<div class='live'><span class='dotlive'></span>Live</div></div>"
       "<div class='hero'><svg width='172' height='172' viewBox='0 0 172 172'>"
       "<circle cx='86' cy='86' r='70' fill='none' stroke='#ece2d3' stroke-width='13'/>"
       "<circle cx='86' cy='86' r='70' fill='none' stroke='"+col+"' stroke-width='13' stroke-linecap='round' "
         "stroke-dasharray='"+String(C,1)+"' stroke-dashoffset='"+String(off,1)+"' transform='rotate(-90 86 86)'/>"
       "<circle cx='86' cy='86' r='50' fill='"+face+"'/>"
       "<text x='86' y='82' text-anchor='middle' font-size='34' fill='"+col+"'>"+mark+"</text>"
       "<text x='86' y='108' text-anchor='middle' font-size='13' font-weight='600' fill='"+wcol+"'>"+word+"</text></svg>"
       "<div class='big' style='color:"+bigC+"'>"+big+"</div>"
       "<div class='sub' style='color:"+subC+"'>"+sub+"</div></div>"
       "<div class='tiles'>"
       "<div class='tile'><div class='tl'>Last movement</div><div class='tv'>"+moveStr+"</div></div>"
       "<div class='tile'><div class='tl'>Last fall</div><div class='tv' style='color:"+fallC+"'>"+fallStr+"</div></div>"
       "</div>"
       "<div class='sec'>Today's activity</div>"+rows+
       "<a class='link' href='/tech'>Technical view &rarr;</a>"
       "<div class='foot'>Built with an ESP32 &middot; one MPU-6500 motion sensor</div>"
       "</div></body></html>";
  return h;
}

String techPage() {
  float pct = min(100.0f, lastForce / 4.0f * 100.0f);
  String barCol = lastForce > 2.0 ? "#cf5a45" : "#3e8e6e";
  String stateC = inAlert ? "#bf5340" : "#3e8e6e";
  String stateV = inAlert ? "FALL" : "normal";

  String h = pageHead("SafeStep - Technical", 1);
  h += "<div class='top'><div><div class='name'>SafeStep</div>"
       "<div class='tag'>Technical view &middot; for evaluators</div></div>"
       "<div style='font-size:12.5px;color:#8a7d6a;background:#efe7d9;padding:7px 13px;border-radius:999px'>MPU-6500</div></div>"
       "<div class='grid'>"
       "<div class='m'><div class='ml'>Live force (g)</div><div class='mv'>"+String(lastForce,2)+"</div></div>"
       "<div class='m'><div class='ml'>Fall threshold</div><div class='mv'>2.00</div></div>"
       "<div class='m'><div class='ml'>State</div><div class='mv' style='color:"+stateC+"'>"+stateV+"</div></div>"
       "<div class='m'><div class='ml'>Last confidence</div><div class='mv'>"+String(lastConf)+"%</div></div>"
       "<div class='m'><div class='ml'>Falls detected</div><div class='mv'>"+String(fallsToday)+"</div></div>"
       "<div class='m'><div class='ml'>Sample rate</div><div class='mv'>20 Hz</div></div>"
       "</div>"
       "<div style='font-size:13px;color:#8a7d6a;margin-bottom:7px'>Impact force vs. threshold</div>"
       "<div class='bar'><div style='height:100%;width:"+String(pct,0)+"%;background:"+barCol+"'></div></div>"
       "<div style='display:flex;justify-content:space-between;font-size:11.5px;color:#a89c88;margin-top:5px'>"
       "<span>0 g</span><span>threshold 2.0 g</span><span>4 g</span></div>"
       "<div class='note'><div style='font-size:14px;font-weight:700;color:#234a3d;margin-bottom:6px'>How detection works</div>"
       "<div style='font-size:13px;color:#6b7d70;line-height:1.7'>The sensor reports acceleration on three axes. "
       "SafeStep computes total force as <span style='font-family:monospace;color:#2f6b50'>sqrt(x&sup2; + y&sup2; + z&sup2;)</span>. "
       "When that crosses the threshold, a fall is flagged and confidence scales with impact: "
       "<span style='font-family:monospace;color:#2f6b50'>min(99, 60 + force &times; 9)</span>.</div></div>"
       "<a class='link' href='/'>&larr; Back to caregiver view</a>"
       "<div class='foot'>Built with an ESP32 &middot; one MPU-6500 motion sensor</div>"
       "</div></body></html>";
  return h;
}

void handleRoot() { server.send(200, "text/html", caregiverPage()); }
void handleTech() { server.send(200, "text/html", techPage()); }

void setup() {
  Serial.begin(115200);
  delay(1000);
  Wire.begin(21, 22);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  myMPU.init();
  myMPU.setAccRange(MPU9250_ACC_RANGE_4G);
  myMPU.setGyrRange(MPU9250_GYRO_RANGE_500);
  myMPU.enableAccDLPF(true);
  myMPU.setAccDLPF(MPU9250_DLPF_6);

  WiFiManager wm;
  Serial.println("Connect to 'SafeStep-Setup' Wi-Fi if not configured yet.");
  wm.autoConnect("SafeStep-Setup");

  Serial.print("Connected! Dashboard at:  http://");
  Serial.println(WiFi.localIP());

  bootTime = millis();
  lastMoveAt = millis();
  addEvent("start", "Monitoring started", "SafeStep is now watching");

  server.on("/", handleRoot);
  server.on("/tech", handleTech);
  server.begin();
}

void loop() {
  server.handleClient();

  xyzFloat acc = myMPU.getGValues();
  float total = sqrt(acc.x*acc.x + acc.y*acc.y + acc.z*acc.z);
  lastForce = total;

  if (total > FALL_THRESHOLD && !inAlert) {
    inAlert = true;
    alertUntil = millis() + 8000;
    fallsToday++;
    everFell = true;
    lastFallAt = millis();
    lastConf = (int)min(99.0f, 60.0f + total * 9.0f);
    digitalWrite(LED_PIN, HIGH);
    addEvent("fall", "Fall detected", "Please check on Grandma");
    Serial.println(">>> FALL DETECTED");
  }
  else if (total > MOVE_THRESHOLD && total < FALL_THRESHOLD) {
    if (!everMoved || millis() - lastMoveAt > 5000) {
      addEvent("move", "Active and moving", "Normal activity");
    }
    everMoved = true;
    lastMoveAt = millis();
  }

  if (inAlert && millis() > alertUntil) {
    inAlert = false;
    digitalWrite(LED_PIN, LOW);
  }

  delay(50);
}