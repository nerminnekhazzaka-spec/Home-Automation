# Firebase Cloud Messaging (FCM) Setup Guide

## Overview
Your Smart Home app now supports **push notifications even when the app is closed**! Follow these steps to complete the setup.

---

## Step 1: Get Your VAPID Key from Firebase Console

1. Go to [Firebase Console](https://console.firebase.google.com)
2. Select your project: **home-automation-43b96**
3. Click the ⚙️ (Settings) icon → **Project settings**
4. Go to the **Cloud Messaging** tab
5. Scroll down to **Web Push certificates**
6. If you don't have a key pair, click **Generate key pair**
7. Copy the **Key pair** value (starts with "B...")

---

## Step 2: Update dashboard.js with Your VAPID Key

Open `dashboard.js` and find line 666:

```javascript
vapidKey: 'BNxj9jPFqvI6KdqPX8sNLLvHYVSvB8bJl3qQQRzKqBXLvwXQlRH8JlH8WxvB8KdqPX8sNLLvHYVSv'
```

Replace the placeholder with your actual VAPID key from Step 1.

---

## Step 3: Install Firebase Functions Dependencies

```bash
cd functions
npm install
cd ..
```

---

## Step 4: Deploy Firebase Functions

```bash
firebase deploy --only functions
```

This will deploy 4 cloud functions:
- `onMotionDetected` - Sends notification when motion is detected
- `onGasLevelChange` - Sends notification for gas warnings/danger
- `onDoorStatusChange` - Sends notification when door opens
- `onAlarmStatusChange` - Sends notification when alarm is armed/disarmed

---

## Step 5: Deploy Your Web App

```bash
firebase deploy --only hosting
```

---

## Step 6: Enable Cloud Messaging API

1. Go to [Google Cloud Console](https://console.cloud.google.com)
2. Select your project
3. Search for "Firebase Cloud Messaging API" in the search bar
4. Click **Enable** if not already enabled

---

## How It Works

### When App is Open:
- Firebase detects sensor changes → Dashboard.js triggers local notifications

### When App is Closed:
- Firebase detects sensor changes → Cloud Function triggers → FCM sends push notification → Notification appears on device

### Device Token Management:
- Each device that opens the dashboard gets a unique FCM token
- Tokens are stored in Firebase Database at `/fcm/tokens/{deviceId}`
- Inactive tokens (> 24 hours) are automatically cleaned up
- Cloud Functions send notifications to all active tokens

---

## Testing Push Notifications

### Method 1: Close the app and trigger a sensor
1. **Close your browser completely** (or close the PWA)
2. Trigger a sensor event (open door, detect motion, etc.)
3. You should receive a push notification!

### Method 2: Test from Firebase Console
1. Go to Firebase Console → **Cloud Messaging**
2. Click **Send your first message**
3. Enter notification title and text
4. Click **Send test message**
5. Enter your FCM token (check console logs for "FCM Token: ...")
6. Click **Test**

### Method 3: Test from Cloud Functions logs
```bash
firebase functions:log
```

Watch for:
- "Motion detected, sending notifications"
- "Successfully sent X notifications"

---

## Troubleshooting

### No notifications when app is closed?
1. Check if FCM token is saved in Firebase Database (`/fcm/tokens`)
2. Verify VAPID key is correct in dashboard.js
3. Check Cloud Functions logs: `firebase functions:log`
4. Ensure Firebase Cloud Messaging API is enabled

### Functions deployment failed?
1. Make sure you're on the Blaze (pay-as-you-go) plan
2. Run `npm install` in the functions directory
3. Check for errors in `firebase deploy --only functions`

### Token errors?
1. Clear browser data and reload
2. Check browser console for FCM errors
3. Verify notification permission is granted

---

## Costs

Firebase Cloud Functions on Blaze plan:
- **First 2 million function invocations/month: FREE**
- Your smart home will likely stay well within free tier
- Each sensor trigger = 1 function invocation

---

## Next Steps

Once deployed, all users who:
1. Open the dashboard
2. Grant notification permission
3. Have the service worker registered

Will receive push notifications **even when the app is completely closed**!

---

## Files Created

- `/functions/index.js` - Cloud Functions code
- `/functions/package.json` - Dependencies
- `/firebase-messaging-sw.js` - FCM service worker
- Updated `/dashboard.js` - FCM token management
- Updated `/firebase.json` - Functions configuration
