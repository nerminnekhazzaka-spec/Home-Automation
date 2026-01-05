// Firebase Cloud Messaging Service Worker

importScripts('https://www.gstatic.com/firebasejs/10.7.1/firebase-app-compat.js');
importScripts('https://www.gstatic.com/firebasejs/10.7.1/firebase-messaging-compat.js');

// Initialize Firebase in the service worker
const firebaseConfig = {
  apiKey: "AIzaSyDyA3WwxWCr9OyU8A-e7ZwEoKLqVd4vEFE",
  authDomain: "home-automation-43b96.firebaseapp.com",
  databaseURL: "https://home-automation-43b96-default-rtdb.europe-west1.firebasedatabase.app",
  projectId: "home-automation-43b96",
  storageBucket: "home-automation-43b96.firebasestorage.app",
  messagingSenderId: "1099114544724",
  appId: "1:1099114544724:web:32cb7f54028ac2d1b2f7c1"
};

firebase.initializeApp(firebaseConfig);

const messaging = firebase.messaging();

// Handle background messages
messaging.onBackgroundMessage((payload) => {
  console.log('Received background message:', payload);

  const notificationTitle = payload.notification.title || 'Smart Home Alert';
  const notificationOptions = {
    body: payload.notification.body || 'New notification from your smart home',
    icon: payload.notification.icon || '/image/iot-logo.png',
    badge: '/image/iot-logo.png',
    tag: payload.data?.tag || 'smart-home-notification',
    data: payload.data || {},
    requireInteraction: payload.data?.requireInteraction === 'true',
    vibrate: [200, 100, 200],
    actions: [
      { action: 'open', title: 'Open Dashboard' },
      { action: 'dismiss', title: 'Dismiss' }
    ]
  };

  return self.registration.showNotification(notificationTitle, notificationOptions);
});

// Handle notification clicks
self.addEventListener('notificationclick', (event) => {
  console.log('Notification clicked:', event);

  event.notification.close();

  if (event.action === 'open' || !event.action) {
    // Open the dashboard
    event.waitUntil(
      clients.matchAll({ type: 'window', includeUncontrolled: true })
        .then((clientList) => {
          // Check if dashboard is already open
          for (const client of clientList) {
            if (client.url.includes('dashboard.html') && 'focus' in client) {
              return client.focus();
            }
          }
          // If not open, open new window
          if (clients.openWindow) {
            return clients.openWindow('/dashboard.html');
          }
        })
    );
  }
});
