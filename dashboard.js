// Firebase Configuration
const firebaseConfig = {
  apiKey: "AIzaSyDyA3WwxWCr9OyU8A-e7ZwEoKLqVd4vEFE",
  authDomain: "home-automation-43b96.firebaseapp.com",
  databaseURL: "https://home-automation-43b96-default-rtdb.europe-west1.firebasedatabase.app",
  projectId: "home-automation-43b96",
  storageBucket: "home-automation-43b96.firebasestorage.app",
  messagingSenderId: "1099114544724",
  appId: "1:1099114544724:web:32cb7f54028ac2d1b2f7c1"
};

// Initialize Firebase
firebase.initializeApp(firebaseConfig);
const database = firebase.database();

// Initialize Firebase Cloud Messaging
let messaging = null;
if (firebase.messaging.isSupported()) {
    messaging = firebase.messaging();

    // Handle foreground messages
    messaging.onMessage((payload) => {
        console.log('Received foreground message:', payload);

        // Show notification even when app is in foreground
        if (window.NotificationUtils && payload.notification) {
            window.NotificationUtils.send(
                payload.notification.title,
                {
                    body: payload.notification.body,
                    icon: payload.notification.icon || '/image/iot-logo.png',
                    data: payload.data
                }
            );
        }
    });
}

// Firebase Database Paths
const SENSOR_PATHS = {
    motion: 'sensors/motion',      // HC-SR501 PIR sensor
    gas: 'sensors/gas',            // MQ-2 gas sensor
    light: 'sensors/light',        // LDR sensor
    door: 'sensors/door',          // Magnetic reed switch
    password: 'security/password', // Keypad password
    alarm: 'security/alarm',       // Alarm system
    fcmTokens: 'fcm/tokens'        // FCM device tokens
};

// Global Variables
let alertTimeout = null;

// DOM Elements
const elements = {
    // Theme Toggle
    themeToggle: document.getElementById('themeToggle'),

    // Connection Status
    connectionStatus: document.getElementById('connectionStatus'),
    connectionText: document.getElementById('connectionText'),
    lastUpdate: document.getElementById('lastUpdate'),

    // Motion Sensor
    motionStatus: document.getElementById('motionStatus'),
    motionValue: document.getElementById('motionValue'),
    motionTime: document.getElementById('motionTime'),

    // Gas Sensor
    gasValue: document.getElementById('gasValue'),
    gasLevel: document.getElementById('gasLevel'),
    gasTime: document.getElementById('gasTime'),
    gasProgress: document.getElementById('gasProgress'),

    // Light Sensor
    lightValue: document.getElementById('lightValue'),
    lightLevel: document.getElementById('lightLevel'),
    lightTime: document.getElementById('lightTime'),
    lightProgress: document.getElementById('lightProgress'),
    lightBar: document.getElementById('lightBar'),

    // Door Sensor
    doorStatus: document.getElementById('doorStatus'),
    doorTime: document.getElementById('doorTime'),
    doorIcon: document.getElementById('doorIcon'),

    // Alert Banner
    alertBanner: document.getElementById('alertBanner'),
    alertMessage: document.getElementById('alertMessage'),
    alertClose: document.getElementById('alertClose'),

    // Password Form
    passwordForm: document.getElementById('passwordForm'),
    passwordInput: document.getElementById('passwordInput'),
    confirmPasswordInput: document.getElementById('confirmPasswordInput'),
    togglePassword: document.getElementById('togglePassword'),
    toggleConfirmPassword: document.getElementById('toggleConfirmPassword'),
    currentPassword: document.getElementById('currentPassword'),
    passwordTime: document.getElementById('passwordTime'),

    // Alarm System
    alarmIndicator: document.getElementById('alarmIndicator'),
    alarmIcon: document.getElementById('alarmIcon'),
    alarmStatusText: document.getElementById('alarmStatusText'),
    armBtn: document.getElementById('armBtn'),
    disarmBtn: document.getElementById('disarmBtn'),
    alarmTime: document.getElementById('alarmTime')
};

// Initialize Dashboard
function initDashboard() {
    console.log('Initializing Smart Home Dashboard...');

    // Setup theme toggle
    initThemeToggle();

    // Setup connection monitoring
    setupConnectionMonitoring();

    // Setup FCM token registration
    setupFCMToken();

    // Setup sensor listeners
    setupMotionSensor();
    setupGasSensor();
    setupLightSensor();
    setupDoorSensor();
    setupPasswordManagement();
    setupAlarmSystem();

    // Setup alert close button
    elements.alertClose.addEventListener('click', hideAlert);

    // Update timestamp every second
    setInterval(updateCurrentTime, 1000);

    console.log('Dashboard initialized successfully');
}

// Theme Toggle Functions
function initThemeToggle() {
    // Check for saved theme preference or default to light mode
    const savedTheme = localStorage.getItem('theme') || 'light';
    setTheme(savedTheme);

    // Setup theme toggle button
    elements.themeToggle.addEventListener('click', toggleTheme);
}

function toggleTheme() {
    const currentTheme = document.body.classList.contains('dark-theme') ? 'dark' : 'light';
    const newTheme = currentTheme === 'light' ? 'dark' : 'light';
    setTheme(newTheme);
}

function setTheme(theme) {
    const icon = elements.themeToggle.querySelector('i');

    if (theme === 'dark') {
        document.body.classList.add('dark-theme');
        icon.classList.remove('fa-moon');
        icon.classList.add('fa-sun');
        localStorage.setItem('theme', 'dark');
    } else {
        document.body.classList.remove('dark-theme');
        icon.classList.remove('fa-sun');
        icon.classList.add('fa-moon');
        localStorage.setItem('theme', 'light');
    }
}

// Connection Monitoring
function setupConnectionMonitoring() {
    const connectedRef = database.ref('.info/connected');

    connectedRef.on('value', (snapshot) => {
        if (snapshot.val() === true) {
            updateConnectionStatus(true);
        } else {
            updateConnectionStatus(false);
        }
    });
}

// Track previous connection state to avoid duplicate notifications
let previousConnectionState = null;

function updateConnectionStatus(connected) {
    if (connected) {
        elements.connectionStatus.classList.add('connected');
        elements.connectionStatus.classList.remove('disconnected');
        elements.connectionText.textContent = 'Connected';

        // Send notification if connection was previously lost
        if (previousConnectionState === false && window.NotificationUtils) {
            window.NotificationUtils.templates.connection.restored();
        }
    } else {
        elements.connectionStatus.classList.remove('connected');
        elements.connectionStatus.classList.add('disconnected');
        elements.connectionText.textContent = 'Disconnected';

        // Send notification on connection loss
        if (previousConnectionState === true && window.NotificationUtils) {
            window.NotificationUtils.templates.connection.lost();
        }
    }

    previousConnectionState = connected;
}

// Motion Sensor (HC-SR501 PIR)
function setupMotionSensor() {
    database.ref(SENSOR_PATHS.motion).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data) {
            updateMotionSensor(data);
        }
    });
}

function updateMotionSensor(data) {
    const isMotionDetected = data.detected || false;
    const statusCircle = elements.motionStatus.querySelector('.status-circle');
    const statusText = elements.motionStatus.querySelector('.status-text');

    if (isMotionDetected) {
        statusCircle.classList.add('active');
        statusText.textContent = 'Motion Detected!';
        elements.motionValue.textContent = 'Active';

        // Show alert
        showAlert('Motion detected in the monitored area!');

        // Send notification
        if (window.NotificationUtils) {
            window.NotificationUtils.templates.motion.detected();
        }
    } else {
        statusCircle.classList.remove('active');
        statusText.textContent = 'No Motion';
        elements.motionValue.textContent = 'Inactive';
    }

    elements.motionTime.textContent = formatTimestamp(data.timestamp);
    updateLastUpdateTime();
}

// Gas Sensor (MQ-2)
function setupGasSensor() {
    database.ref(SENSOR_PATHS.gas).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data) {
            updateGasSensor(data);
        }
    });
}

function updateGasSensor(data) {
    const gasValue = data.ppm || 0;
    const maxValue = 1000; // Maximum PPM for display
    const threshold = 300; // Alert threshold

    // Update value display
    elements.gasValue.textContent = gasValue;

    // Update progress ring (fixed radius for SVG with viewBox)
    const percentage = Math.min((gasValue / maxValue) * 100, 100);
    const radius = 52; // Fixed radius matching SVG
    const circumference = 2 * Math.PI * radius;
    const offset = circumference - (percentage / 100) * circumference;
    elements.gasProgress.style.strokeDashoffset = offset;
    elements.gasProgress.style.strokeDasharray = circumference;

    // Update level badge
    let level = 'Good';
    let levelClass = 'good';

    if (gasValue >= threshold) {
        level = 'Danger';
        levelClass = 'danger';
        showAlert(`Warning! High gas levels detected: ${gasValue} ppm`);

        // Send critical gas notification
        if (window.NotificationUtils) {
            window.NotificationUtils.templates.gas.danger(gasValue);
        }
    } else if (gasValue >= 200) {
        level = 'Warning';
        levelClass = 'warning';

        // Send warning gas notification
        if (window.NotificationUtils) {
            window.NotificationUtils.templates.gas.warning(gasValue);
        }
    }

    elements.gasLevel.textContent = level;
    elements.gasLevel.className = `level-badge ${levelClass}`;

    elements.gasTime.textContent = formatTimestamp(data.timestamp);
    updateLastUpdateTime();
}

// Light Sensor (LDR)
function setupLightSensor() {
    database.ref(SENSOR_PATHS.light).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data) {
            updateLightSensor(data);
        }
    });
}

function updateLightSensor(data) {
    const lightValue = data.percentage || 0;

    // Update value display
    elements.lightValue.textContent = lightValue;

    // Update progress ring (fixed radius for SVG with viewBox)
    const radius = 52; // Fixed radius matching SVG
    const circumference = 2 * Math.PI * radius;
    const offset = circumference - (lightValue / 100) * circumference;
    elements.lightProgress.style.strokeDashoffset = offset;
    elements.lightProgress.style.strokeDasharray = circumference;

    // Update light bar
    elements.lightBar.style.width = `${lightValue}%`;

    // Update level badge
    let level = 'Dark';
    let levelClass = 'dark';

    if (lightValue >= 70) {
        level = 'Very Bright';
        levelClass = 'bright';
    } else if (lightValue >= 40) {
        level = 'Bright';
        levelClass = 'bright';
    } else if (lightValue >= 20) {
        level = 'Dim';
        levelClass = 'warning';
    }

    elements.lightLevel.textContent = level;
    elements.lightLevel.className = `level-badge ${levelClass}`;

    elements.lightTime.textContent = formatTimestamp(data.timestamp);
    updateLastUpdateTime();
}

// Door Sensor (Magnetic Reed Switch)
function setupDoorSensor() {
    database.ref(SENSOR_PATHS.door).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data) {
            updateDoorSensor(data);
        }
    });
}

function updateDoorSensor(data) {
    const isOpen = data.open || false;
    const statusCircle = elements.doorStatus.querySelector('.status-circle');
    const statusText = elements.doorStatus.querySelector('.status-text');
    const iconElement = elements.doorIcon.querySelector('i');

    if (isOpen) {
        statusCircle.classList.add('active');
        statusText.textContent = 'Open';
        elements.doorIcon.classList.add('open');
        iconElement.className = 'fas fa-door-open';

        // Show alert
        showAlert('Door opened!');

        // Send notification - check if alarm is armed
        if (window.NotificationUtils) {
            // Check alarm status from Firebase
            database.ref(SENSOR_PATHS.alarm).once('value').then((snapshot) => {
                const alarmData = snapshot.val();
                if (alarmData && alarmData.armed) {
                    // Door opened while armed - security alert!
                    window.NotificationUtils.templates.door.openedWhileArmed();
                } else {
                    // Normal door opened notification
                    window.NotificationUtils.templates.door.opened();
                }
            });
        }
    } else {
        statusCircle.classList.remove('active');
        statusText.textContent = 'Closed';
        elements.doorIcon.classList.remove('open');
        iconElement.className = 'fas fa-door-closed';
    }

    elements.doorTime.textContent = formatTimestamp(data.timestamp);
    updateLastUpdateTime();
}

// Alert System
function showAlert(message) {
    elements.alertMessage.textContent = message;
    elements.alertBanner.classList.add('show');

    // Auto-hide after 5 seconds
    if (alertTimeout) {
        clearTimeout(alertTimeout);
    }

    alertTimeout = setTimeout(() => {
        hideAlert();
    }, 5000);
}

function hideAlert() {
    elements.alertBanner.classList.remove('show');
    if (alertTimeout) {
        clearTimeout(alertTimeout);
        alertTimeout = null;
    }
}

// Utility Functions
function formatTimestamp(timestamp) {
    if (!timestamp) return '--:--:--';

    const date = new Date(timestamp);
    const hours = String(date.getHours()).padStart(2, '0');
    const minutes = String(date.getMinutes()).padStart(2, '0');
    const seconds = String(date.getSeconds()).padStart(2, '0');

    return `${hours}:${minutes}:${seconds}`;
}

function updateCurrentTime() {
    const now = new Date();
    const hours = String(now.getHours()).padStart(2, '0');
    const minutes = String(now.getMinutes()).padStart(2, '0');
    const seconds = String(now.getSeconds()).padStart(2, '0');

    elements.lastUpdate.textContent = `${hours}:${minutes}:${seconds}`;
}

function updateLastUpdateTime() {
    const now = new Date();
    const hours = String(now.getHours()).padStart(2, '0');
    const minutes = String(now.getMinutes()).padStart(2, '0');
    const seconds = String(now.getSeconds()).padStart(2, '0');

    elements.lastUpdate.textContent = `${hours}:${minutes}:${seconds}`;
}

// Password Management
function setupPasswordManagement() {
    // Load current password from Firebase
    database.ref(SENSOR_PATHS.password).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data && data.value) {
            updatePasswordDisplay(data);
        }
    });

    // Setup password visibility toggles
    elements.togglePassword.addEventListener('click', () => {
        togglePasswordVisibility(elements.passwordInput, elements.togglePassword);
    });

    elements.toggleConfirmPassword.addEventListener('click', () => {
        togglePasswordVisibility(elements.confirmPasswordInput, elements.toggleConfirmPassword);
    });

    // Setup form submission
    elements.passwordForm.addEventListener('submit', handlePasswordSubmit);

    // Only allow numeric input
    [elements.passwordInput, elements.confirmPasswordInput].forEach(input => {
        input.addEventListener('input', (e) => {
            e.target.value = e.target.value.replace(/[^0-9]/g, '');
        });
    });
}

function togglePasswordVisibility(input, button) {
    const icon = button.querySelector('i');

    if (input.type === 'password') {
        input.type = 'text';
        icon.classList.remove('fa-eye');
        icon.classList.add('fa-eye-slash');
        button.classList.add('active');
    } else {
        input.type = 'password';
        icon.classList.remove('fa-eye-slash');
        icon.classList.add('fa-eye');
        button.classList.remove('active');
    }
}

function handlePasswordSubmit(e) {
    e.preventDefault();

    const password = elements.passwordInput.value.trim();
    const confirmPassword = elements.confirmPasswordInput.value.trim();

    // Validation
    if (password.length < 4 || password.length > 8) {
        showAlert('Password must be 4-8 digits long');
        return;
    }

    if (password !== confirmPassword) {
        showAlert('Passwords do not match!');
        return;
    }

    // Save to Firebase
    const passwordData = {
        value: password,
        timestamp: Date.now(),
        lastUpdated: new Date().toISOString()
    };

    database.ref(SENSOR_PATHS.password).set(passwordData)
        .then(() => {
            showAlert('Password saved successfully!');
            // Clear form
            elements.passwordInput.value = '';
            elements.confirmPasswordInput.value = '';
            // Reset visibility
            elements.passwordInput.type = 'password';
            elements.confirmPasswordInput.type = 'password';
            elements.togglePassword.querySelector('i').className = 'fas fa-eye';
            elements.toggleConfirmPassword.querySelector('i').className = 'fas fa-eye';
            elements.togglePassword.classList.remove('active');
            elements.toggleConfirmPassword.classList.remove('active');
        })
        .catch((error) => {
            console.error('Error saving password:', error);
            showAlert('Failed to save password. Please try again.');
        });
}

function updatePasswordDisplay(data) {
    if (data.value) {
        elements.currentPassword.textContent = data.value;
        elements.passwordTime.textContent = formatTimestamp(data.timestamp);
    } else {
        elements.currentPassword.textContent = 'Not Set';
        elements.passwordTime.textContent = '--';
    }
}

// Alarm System Management
function setupAlarmSystem() {
    // Load current alarm state from Firebase
    database.ref(SENSOR_PATHS.alarm).on('value', (snapshot) => {
        const data = snapshot.val();
        if (data) {
            updateAlarmDisplay(data);
        } else {
            // Initialize with disarmed state if no data exists
            updateAlarmDisplay({ armed: false });
        }
    });

    // Setup button event listeners
    elements.armBtn.addEventListener('click', handleArmAlarm);
    elements.disarmBtn.addEventListener('click', handleDisarmAlarm);
}

function handleArmAlarm() {
    const alarmData = {
        armed: true,
        timestamp: Date.now(),
        lastUpdated: new Date().toISOString()
    };

    database.ref(SENSOR_PATHS.alarm).set(alarmData)
        .then(() => {
            showAlert('Alarm system armed successfully!');

            // Send notification
            if (window.NotificationUtils) {
                window.NotificationUtils.templates.alarm.armed();
            }
        })
        .catch((error) => {
            console.error('Error arming alarm:', error);
            showAlert('Failed to arm alarm. Please try again.');
        });
}

function handleDisarmAlarm() {
    const alarmData = {
        armed: false,
        timestamp: Date.now(),
        lastUpdated: new Date().toISOString()
    };

    database.ref(SENSOR_PATHS.alarm).set(alarmData)
        .then(() => {
            showAlert('Alarm system disarmed successfully!');

            // Send notification
            if (window.NotificationUtils) {
                window.NotificationUtils.templates.alarm.disarmed();
            }
        })
        .catch((error) => {
            console.error('Error disarming alarm:', error);
            showAlert('Failed to disarm alarm. Please try again.');
        });
}

function updateAlarmDisplay(data) {
    const isArmed = data.armed || false;

    if (isArmed) {
        // Armed state
        elements.alarmIndicator.classList.add('armed');
        elements.alarmStatusText.textContent = 'Armed';
        elements.alarmIcon.style.color = '#f56565';

        // Disable arm button, enable disarm button
        elements.armBtn.disabled = true;
        elements.disarmBtn.disabled = false;
    } else {
        // Disarmed state
        elements.alarmIndicator.classList.remove('armed');
        elements.alarmStatusText.textContent = 'Disarmed';
        elements.alarmIcon.style.color = '#48bb78';

        // Enable arm button, disable disarm button
        elements.armBtn.disabled = false;
        elements.disarmBtn.disabled = true;
    }

    // Update timestamp
    if (data.timestamp) {
        elements.alarmTime.textContent = formatTimestamp(data.timestamp);
    } else {
        elements.alarmTime.textContent = '--';
    }
}

// FCM Token Management
async function setupFCMToken() {
    if (!messaging) {
        console.log('FCM not supported on this browser');
        return;
    }

    try {
        // Request notification permission first
        const permission = await Notification.requestPermission();

        if (permission !== 'granted') {
            console.log('Notification permission not granted');
            return;
        }

        // Get FCM token
        const token = await messaging.getToken({
            vapidKey: 'BC3OxmQW6tYnukkHxQsEw-6IAMzuYT0mBQjZhdb5XTTXP5PnxKaj9jvjv8qd36zEHiXCEqlST7VTLH1t7TqUHI4'
        });

        if (token) {
            console.log('FCM Token:', token);

            // Save token to Firebase Database with device info
            const deviceId = generateDeviceId();
            await database.ref(`${SENSOR_PATHS.fcmTokens}/${deviceId}`).set({
                token: token,
                timestamp: Date.now(),
                userAgent: navigator.userAgent,
                lastActive: Date.now()
            });

            console.log('FCM token saved to database');

            // Update last active timestamp periodically
            setInterval(() => {
                database.ref(`${SENSOR_PATHS.fcmTokens}/${deviceId}/lastActive`).set(Date.now());
            }, 60000); // Update every minute

        } else {
            console.log('No FCM token available');
        }

    } catch (error) {
        console.error('Error getting FCM token:', error);
    }
}

// Generate a unique device ID
function generateDeviceId() {
    let deviceId = localStorage.getItem('deviceId');

    if (!deviceId) {
        deviceId = 'device_' + Math.random().toString(36).substr(2, 9) + '_' + Date.now();
        localStorage.setItem('deviceId', deviceId);
    }

    return deviceId;
}

// Initialize dashboard when DOM is loaded
document.addEventListener('DOMContentLoaded', initDashboard);

// Export functions for testing (optional)
if (typeof module !== 'undefined' && module.exports) {
    module.exports = {
        formatTimestamp,
        updateMotionSensor,
        updateGasSensor,
        updateLightSensor,
        updateDoorSensor
    };
}
