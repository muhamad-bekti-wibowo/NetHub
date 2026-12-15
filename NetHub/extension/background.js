const NATIVE_HOST = "com.mbektiw.nethub";

const DEFAULT_IGNORED_EXTENSIONS = new Set([
  "crdownload",
  "tmp",
  "part"
]);

async function isIntegrationEnabled() {
  const data = await chrome.storage.local.get({ enabled: true, minSizeBytes: 0 });
  return data;
}

function getExtension(filenameOrUrl) {
  const clean = (filenameOrUrl || "").split("?")[0].split("#")[0];
  const dot = clean.lastIndexOf(".");
  if (dot < 0) return "";
  return clean.slice(dot + 1).toLowerCase();
}

async function getCookiesHeader(url) {
  try {
    const cookies = await chrome.cookies.getAll({ url });
    if (!cookies || cookies.length === 0) return "";
    return cookies.map((c) => `${c.name}=${c.value}`).join("; ");
  } catch {
    return "";
  }
}

function sendToNetHub(payload) {
  return new Promise((resolve) => {
    chrome.runtime.sendNativeMessage(NATIVE_HOST, payload, (response) => {
      if (chrome.runtime.lastError) {
        resolve({ ok: false, error: chrome.runtime.lastError.message });
        return;
      }
      resolve(response || { ok: false });
    });
  });
}

chrome.downloads.onCreated.addListener(async (downloadItem) => {
  if (!downloadItem || !downloadItem.url) return;
  if (!downloadItem.url.startsWith("http://") && !downloadItem.url.startsWith("https://")) {
    return;
  }

  const ext = getExtension(downloadItem.filename || downloadItem.url);
  if (DEFAULT_IGNORED_EXTENSIONS.has(ext)) return;

  const settings = await isIntegrationEnabled();
  if (!settings.enabled) return;

  if (
    settings.minSizeBytes > 0 &&
    typeof downloadItem.fileSize === "number" &&
    downloadItem.fileSize > 0 &&
    downloadItem.fileSize < settings.minSizeBytes
  ) {
    return;
  }

  const cookieHeader = await getCookiesHeader(downloadItem.url);

  const response = await sendToNetHub({
    type: "add_download",
    url: downloadItem.finalUrl || downloadItem.url,
    referrer: downloadItem.referrer || "",
    filename: downloadItem.filename || "",
    mime: downloadItem.mime || "",
    fileSize: downloadItem.fileSize || -1,
    cookies: cookieHeader
  });

  if (response && response.ok) {
    try {
      await chrome.downloads.cancel(downloadItem.id);
      await chrome.downloads.erase({ id: downloadItem.id });
    } catch {
      // Download might have already completed before cancel
    }
  }
});
