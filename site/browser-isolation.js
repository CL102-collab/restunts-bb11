"use strict";

const browserIsolationWorker = new URL("browser-isolation-worker.js", document.currentScript.src);

function browserIsolationWorkerControlsPage() {
    return navigator.serviceWorker?.controller?.scriptURL === browserIsolationWorker.href;
}

function browserGameIsReady() {
    return window.crossOriginIsolated && typeof SharedArrayBuffer === "function" &&
        browserIsolationWorkerControlsPage();
}

async function activateBrowserIsolation() {
    const workers = navigator.serviceWorker;
    const registration = await workers?.register(browserIsolationWorker);
    if (!registration) {
        throw new Error("The browser game could not establish cross-origin isolation.");
    }
    await workers.ready;
}
