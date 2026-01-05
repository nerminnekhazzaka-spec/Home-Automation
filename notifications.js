// Notification Utilities for Smart Home Monitor

// Send a local notification through the service worker
async function sendNotification(title, options = {}) {
    // Check if notifications are supported
    if (!('Notification' in window)) {
        console.log('This browser does not support notifications');
        return;
    }

    // Check permission
    if (Notification.permission !== 'granted') {
        console.log('Notification permission not granted');
        return;
    }

    // Get service worker registration
    if ('serviceWorker' in navigator) {
        const registration = await navigator.serviceWorker.ready;

        // Default options
        const defaultOptions = {
            icon: '/image/iot-logo.png',
            badge: '/image/iot-logo.png',
            vibrate: [200, 100, 200],
            tag: 'smart-home-notification',
            requireInteraction: false,
            ...options
        };

        // Show notification through service worker
        registration.showNotification(title, defaultOptions);
    }
}

// Notification templates for different sensor events
const NotificationTemplates = {
    motion: {
        detected: () => sendNotification('Motion Detected!', {
            body: 'Movement detected in your home',
            icon: '/image/iot-logo.png',
            tag: 'motion-alert',
            requireInteraction: true,
            actions: [
                { action: 'view', title: 'View Dashboard' },
                { action: 'dismiss', title: 'Dismiss' }
            ]
        })
    },

    gas: {
        warning: (level) => sendNotification('Gas Level Warning!', {
            body: `High gas concentration detected: ${level} ppm`,
            icon: '/image/iot-logo.png',
            tag: 'gas-alert',
            requireInteraction: true,
            urgency: 'high',
            actions: [
                { action: 'view', title: 'View Details' },
                { action: 'dismiss', title: 'Dismiss' }
            ]
        }),

        danger: (level) => sendNotification('⚠️ GAS DANGER!', {
            body: `CRITICAL: Gas level at ${level} ppm. Take immediate action!`,
            icon: '/image/iot-logo.png',
            tag: 'gas-danger',
            requireInteraction: true,
            urgency: 'critical',
            vibrate: [300, 100, 300, 100, 300],
            actions: [
                { action: 'view', title: 'View Dashboard' }
            ]
        })
    },

    door: {
        opened: () => sendNotification('Door Opened', {
            body: 'Your door has been opened',
            icon: '/image/iot-logo.png',
            tag: 'door-alert',
            actions: [
                { action: 'view', title: 'View Dashboard' },
                { action: 'dismiss', title: 'Dismiss' }
            ]
        }),

        openedWhileArmed: () => sendNotification('🚨 Security Alert!', {
            body: 'Door opened while alarm is armed!',
            icon: '/image/iot-logo.png',
            tag: 'security-alert',
            requireInteraction: true,
            vibrate: [300, 100, 300, 100, 300],
            actions: [
                { action: 'view', title: 'View Dashboard' }
            ]
        })
    },

    alarm: {
        armed: () => sendNotification('Alarm Armed', {
            body: 'Your security system is now armed',
            icon: '/image/iot-logo.png',
            tag: 'alarm-status'
        }),

        disarmed: () => sendNotification('Alarm Disarmed', {
            body: 'Your security system is now disarmed',
            icon: '/image/iot-logo.png',
            tag: 'alarm-status'
        }),

        triggered: () => sendNotification('🚨 ALARM TRIGGERED!', {
            body: 'Your security alarm has been activated!',
            icon: '/image/iot-logo.png',
            tag: 'alarm-triggered',
            requireInteraction: true,
            vibrate: [500, 200, 500, 200, 500],
            actions: [
                { action: 'view', title: 'View Dashboard' }
            ]
        })
    },

    connection: {
        lost: () => sendNotification('Connection Lost', {
            body: 'Lost connection to smart home sensors',
            icon: '/image/iot-logo.png',
            tag: 'connection-status'
        }),

        restored: () => sendNotification('Connection Restored', {
            body: 'Reconnected to smart home sensors',
            icon: '/image/iot-logo.png',
            tag: 'connection-status'
        })
    }
};

// Utility to check notification permission status
function getNotificationPermission() {
    if (!('Notification' in window)) {
        return 'unsupported';
    }
    return Notification.permission;
}

// Request notification permission with user-friendly prompt
async function requestNotificationPermission() {
    if (!('Notification' in window)) {
        console.log('Notifications not supported');
        return false;
    }

    if (Notification.permission === 'granted') {
        return true;
    }

    if (Notification.permission === 'denied') {
        return false;
    }

    const permission = await Notification.requestPermission();
    return permission === 'granted';
}

// Export functions for use in dashboard.js
window.NotificationUtils = {
    send: sendNotification,
    templates: NotificationTemplates,
    getPermission: getNotificationPermission,
    requestPermission: requestNotificationPermission
};
