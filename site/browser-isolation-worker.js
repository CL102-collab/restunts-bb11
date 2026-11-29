"use strict";

const gameEntry = new URL("game/restunts.html", self.registration.scope);
const gameRuntime = new URL("runtime.html", gameEntry);

self.addEventListener("install", (event) => {
    event.waitUntil(self.skipWaiting());
});

self.addEventListener("fetch", (event) => {
    if (event.request.mode !== "navigate" || event.request.method !== "GET") {
        return;
    }
    event.respondWith(isolateNavigation(event.request));
});

async function isolateNavigation(request) {
    // Keep the public URL for bookmarks, relative assets, and the game's stored settings.
    const url = new URL(request.url);
    const response = url.origin === gameEntry.origin && url.pathname === gameEntry.pathname ?
        await fetch(gameRuntime) : await fetch(request);
    if (!response.ok) {
        return response;
    }
    const headers = new Headers(response.headers);
    headers.set("Cross-Origin-Opener-Policy", "same-origin");
    headers.set("Cross-Origin-Embedder-Policy", "require-corp");
    return new Response(response.body, { status: response.status, statusText: response.statusText, headers });
}
