#pragma once
const char* html_settings = R"rawliteral(
<!DOCTYPE html>
<html lang="en">

<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>DeskThing Setup</title>
  <style>
    body {
      font-family: Arial, sans-serif;
      margin: 24px;
    }

    input,
    select {
      display: block;
      margin-bottom: 10px;
      padding: 8px;
      width: min(300px, 100%);
      box-sizing: border-box;
    }

    button {
      padding: 10px 20px;
    }
  </style>
</head>

<body>
  <h1>DeskThing Setup</h1>

  <p>
    Blank fields keep their saved values. Your DeskThing restarts after saving.
  </p>
  <h2>WiFi</h2>
  <label for="ssid">Network name (SSID)</label>
  <input type="text" id="ssid" maxlength="32" autocomplete="off">
  <label for="password">Password (blank with a new SSID means an open network)</label>
  <input type="password" id="password" maxlength="64" autocomplete="off">
  <h2>Weather</h2>
  <label for="apiKey">OpenWeather API key</label>
  <input type="password" id="apiKey" maxlength="128" autocomplete="off">
  <label for="latitude">Latitude (example: 40.7128)</label>
  <input type="text" id="latitude" maxlength="15" autocomplete="off">
  <label for="longitude">Longitude (example: -74.0060)</label>
  <input type="text" id="longitude" maxlength="15" autocomplete="off">
  <label for="units">Temperature units</label>
  <select id="units">
    <option value="">Keep saved units (Fahrenheit on a new device)</option>
    <option value="F">Fahrenheit</option>
    <option value="C">Celsius</option>
  </select>
  <h2>Clock</h2>
  <label for="timezone">Time zone</label>
  <select id="timezone">
    <option value="">Keep saved time zone</option>
    <option value="UTC0" data-zones="UTC Etc/UTC">UTC</option>
    <option value="HST10" data-zones="Pacific/Honolulu">Hawaii</option>
    <option value="AKST9AKDT,M3.2.0,M11.1.0" data-zones="America/Anchorage">Alaska</option>
    <option value="PST8PDT,M3.2.0,M11.1.0" data-zones="America/Los_Angeles">US Pacific</option>
    <option value="MST7" data-zones="America/Phoenix">Arizona</option>
    <option value="MST7MDT,M3.2.0,M11.1.0" data-zones="America/Denver America/Boise">US Mountain</option>
    <option value="CST6CDT,M3.2.0,M11.1.0" data-zones="America/Chicago America/Winnipeg">US Central</option>
    <option value="EST5EDT,M3.2.0/2,M11.1.0/2" data-zones="America/New_York America/Detroit America/Toronto">US Eastern</option>
    <option value="AST4ADT,M3.2.0,M11.1.0" data-zones="America/Halifax">Atlantic Canada</option>
    <option value="BRT3" data-zones="America/Sao_Paulo America/Buenos_Aires America/Argentina/Buenos_Aires">Brazil (Sao Paulo), Argentina</option>
    <option value="GMT0BST,M3.5.0/1,M10.5.0" data-zones="Europe/London">United Kingdom</option>
    <option value="GMT0IST,M3.5.0/1,M10.5.0" data-zones="Europe/Dublin">Ireland</option>
    <option value="WET0WEST,M3.5.0/1,M10.5.0" data-zones="Europe/Lisbon">Portugal</option>
    <option value="CET-1CEST,M3.5.0,M10.5.0/3" data-zones="Europe/Paris Europe/Berlin Europe/Madrid Europe/Rome Europe/Amsterdam Europe/Brussels Europe/Vienna Europe/Zurich Europe/Stockholm Europe/Oslo Europe/Copenhagen Europe/Warsaw Europe/Prague Europe/Budapest">Central Europe</option>
    <option value="EET-2EEST,M3.5.0/3,M10.5.0/4" data-zones="Europe/Athens Europe/Helsinki Europe/Bucharest Europe/Sofia Europe/Kiev Europe/Kyiv">Eastern Europe</option>
    <option value="SAST-2" data-zones="Africa/Johannesburg">South Africa</option>
    <option value="GST-4" data-zones="Asia/Dubai">Gulf (Dubai)</option>
    <option value="IST-5:30" data-zones="Asia/Kolkata Asia/Calcutta">India</option>
    <option value="ICT-7" data-zones="Asia/Bangkok Asia/Jakarta Asia/Ho_Chi_Minh Asia/Saigon">Thailand, Vietnam, Jakarta</option>
    <option value="CST-8" data-zones="Asia/Shanghai Asia/Singapore Asia/Hong_Kong Asia/Taipei Asia/Manila Australia/Perth">China, Singapore, Perth</option>
    <option value="JST-9" data-zones="Asia/Tokyo Asia/Seoul">Japan, Korea</option>
    <option value="ACST-9:30ACDT,M10.1.0,M4.1.0/3" data-zones="Australia/Adelaide">Adelaide</option>
    <option value="AEST-10" data-zones="Australia/Brisbane">Brisbane</option>
    <option value="AEST-10AEDT,M10.1.0,M4.1.0/3" data-zones="Australia/Sydney Australia/Melbourne Australia/Hobart">Sydney, Melbourne</option>
    <option value="NZST-12NZDT,M9.5.0,M4.1.0/3" data-zones="Pacific/Auckland">New Zealand</option>
    <option value="custom">Other (POSIX TZ string)</option>
  </select>
  <div id="customZone" hidden>
    <label for="customTimezone">POSIX TZ string (example: PKT-5)</label>
    <input type="text" id="customTimezone" maxlength="63" autocomplete="off">
  </div>
  <button id="connect" onclick="sendSettings()">Save and Restart</button>
  <p id="status" role="status"></p>

  <script>
    const field = id => document.getElementById(id);
    const zone = field('timezone');
    const showCustom = () => { field('customZone').hidden = zone.value !== 'custom'; };
    zone.addEventListener('change', showCustom);
    // Preselect the browser's own time zone when it is in the list.
    const local = Intl.DateTimeFormat().resolvedOptions().timeZone;
    for (const option of zone.options) {
      if ((option.dataset.zones || '').split(' ').includes(local)) option.selected = true;
    }
    showCustom();

    async function sendSettings() {
      const button = field('connect');
      const status = field('status');
      const custom = field('customTimezone').value.trim();
      if (zone.value === 'custom' && !custom) {
        status.textContent = 'Enter a POSIX TZ string or choose a time zone.';
        return;
      }
      button.disabled = true;
      status.textContent = 'Sending settings...';
      try {
        const response = await fetch("/upload", {
          method: "POST",
          headers: {
            "Content-Type": "application/json"
          },
          body: JSON.stringify({
            ssid: field('ssid').value,
            password: field('password').value,
            apiKey: field('apiKey').value.trim(),
            latitude: field('latitude').value.trim(),
            longitude: field('longitude').value.trim(),
            timezone: zone.value === 'custom' ? custom : zone.value,
            units: field('units').value
          })
        });
        status.textContent = await response.text();
        if (!response.ok) button.disabled = false;
        else setTimeout(() => { button.disabled = false; }, 8000);
      } catch (error) {
        status.textContent = 'Could not send settings. Check your connection and retry.';
        button.disabled = false;
      }
    }
  </script>
</body>
</html>
)rawliteral";
