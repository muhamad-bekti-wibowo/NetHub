const NATIVE_HOST = "com.mbektiw.nethub";

const toggle = document.getElementById("toggleEnabled");
const statusText = document.getElementById("statusText");

function checkHost() {
  chrome.runtime.sendNativeMessage(NATIVE_HOST, { type: "ping" }, (resp) => {
    if (chrome.runtime.lastError) {
      statusText.textContent = "Belum terhubung: " + chrome.runtime.lastError.message;
      return;
    }
    if (resp && resp.ok) {
      statusText.textContent = resp.appRunning
        ? "Terhubung ke NetHub."
        : "Host siap (aplikasi NetHub belum berjalan).";
    } else {
      statusText.textContent = "Status tidak diketahui.";
    }
  });
}

chrome.storage.local.get({ enabled: true }, (data) => {
  toggle.checked = Boolean(data.enabled);
});

toggle.addEventListener("change", () => {
  chrome.storage.local.set({ enabled: toggle.checked });
});

checkHost();
