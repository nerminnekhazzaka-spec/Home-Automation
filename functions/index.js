const {onValueWritten} = require("firebase-functions/v2/database");
const admin = require("firebase-admin");

admin.initializeApp();

// Send notification when motion is detected
exports.onMotionDetected = onValueWritten(
  {
    ref: "/sensors/motion",
    region: "europe-west1",
  },
  async (event) => {
    const newData = event.data.after.val();
    const previousData = event.data.before.val();

    // Only send notification if motion was just detected (changed from false to true)
    if (newData.detected && (!previousData || !previousData.detected)) {
      console.log("Motion detected, sending notifications");

      const tokens = await getActiveTokens();

      if (tokens.length === 0) {
        console.log("No active tokens found");
        return;
      }

      const message = {
        notification: {
          title: "Motion Detected!",
          body: "Movement detected in your home",
        },
        webpush: {
          notification: {
            icon: "/image/iot-logo.png",
          },
        },
        data: {
          type: "motion",
          tag: "motion-alert",
          requireInteraction: "true",
        },
        tokens: tokens,
      };

      return sendNotification(message);
    }
  }
);

// Send notification when gas level is dangerous
exports.onGasLevelChange = onValueWritten(
  {
    ref: "/sensors/gas",
    region: "europe-west1",
  },
  async (event) => {
    const newData = event.data.after.val();
    const gasLevel = newData.ppm || 0;

    // Send notification if gas level is dangerous (>= 300 ppm)
    if (gasLevel >= 300) {
      console.log(`Dangerous gas level detected: ${gasLevel} ppm`);

      const tokens = await getActiveTokens();

      if (tokens.length === 0) {
        console.log("No active tokens found");
        return;
      }

      const message = {
        notification: {
          title: "⚠️ GAS DANGER!",
          body: `CRITICAL: Gas level at ${gasLevel} ppm. Take immediate action!`,
        },
        webpush: {
          notification: {
            icon: "/image/iot-logo.png",
          },
        },
        data: {
          type: "gas",
          level: gasLevel.toString(),
          tag: "gas-danger",
          requireInteraction: "true",
        },
        tokens: tokens,
      };

      return sendNotification(message);
    } else if (gasLevel >= 200) {
      console.log(`Gas warning level: ${gasLevel} ppm`);

      const tokens = await getActiveTokens();

      if (tokens.length === 0) {
        console.log("No active tokens found");
        return;
      }

      const message = {
        notification: {
          title: "Gas Level Warning",
          body: `High gas concentration detected: ${gasLevel} ppm`,
        },
        webpush: {
          notification: {
            icon: "/image/iot-logo.png",
          },
        },
        data: {
          type: "gas",
          level: gasLevel.toString(),
          tag: "gas-alert",
          requireInteraction: "true",
        },
        tokens: tokens,
      };

      return sendNotification(message);
    }
  }
);

// Send notification when door opens
exports.onDoorStatusChange = onValueWritten(
  {
    ref: "/sensors/door",
    region: "europe-west1",
  },
  async (event) => {
    const newData = event.data.after.val();
    const previousData = event.data.before.val();

    // Only send notification if door was just opened
    if (newData.open && (!previousData || !previousData.open)) {
      console.log("Door opened, checking alarm status");

      // Check if alarm is armed
      const alarmSnapshot = await admin.database().ref("/security/alarm").once("value");
      const alarmData = alarmSnapshot.val();
      const isArmed = alarmData && alarmData.armed;

      const tokens = await getActiveTokens();

      if (tokens.length === 0) {
        console.log("No active tokens found");
        return;
      }

      let message;

      if (isArmed) {
        // Security alert - door opened while armed
        message = {
          notification: {
            title: "🚨 Security Alert!",
            body: "Door opened while alarm is armed!",
          },
          webpush: {
            notification: {
              icon: "/image/iot-logo.png",
            },
          },
          data: {
            type: "door",
            armed: "true",
            tag: "security-alert",
            requireInteraction: "true",
          },
          tokens: tokens,
        };
      } else {
        // Normal door opened notification
        message = {
          notification: {
            title: "Door Opened",
            body: "Your door has been opened",
          },
          webpush: {
            notification: {
              icon: "/image/iot-logo.png",
            },
          },
          data: {
            type: "door",
            armed: "false",
            tag: "door-alert",
          },
          tokens: tokens,
        };
      }

      return sendNotification(message);
    }
  }
);

// Send notification when alarm is armed/disarmed
exports.onAlarmStatusChange = onValueWritten(
  {
    ref: "/security/alarm",
    region: "europe-west1",
  },
  async (event) => {
    const newData = event.data.after.val();
    const previousData = event.data.before.val();

    // Only send notification if status actually changed
    if (previousData && newData.armed !== previousData.armed) {
      console.log(`Alarm status changed to: ${newData.armed ? "Armed" : "Disarmed"}`);

      const tokens = await getActiveTokens();

      if (tokens.length === 0) {
        console.log("No active tokens found");
        return;
      }

      const message = {
        notification: {
          title: newData.armed ? "Alarm Armed" : "Alarm Disarmed",
          body: `Your security system is now ${newData.armed ? "armed" : "disarmed"}`,
        },
        webpush: {
          notification: {
            icon: "/image/iot-logo.png",
          },
        },
        data: {
          type: "alarm",
          armed: newData.armed.toString(),
          tag: "alarm-status",
        },
        tokens: tokens,
      };

      return sendNotification(message);
    }
  }
);

// Helper function to get all active FCM tokens
async function getActiveTokens() {
  try {
    const snapshot = await admin.database().ref("/fcm/tokens").once("value");
    const tokenData = snapshot.val();

    if (!tokenData) {
      return [];
    }

    const tokens = [];
    const now = Date.now();
    const activeThreshold = 24 * 60 * 60 * 1000; // 24 hours

    for (const deviceId in tokenData) {
      const device = tokenData[deviceId];

      // Only include tokens from devices active in last 24 hours
      if (device.token && (now - device.lastActive) < activeThreshold) {
        tokens.push(device.token);
      }
    }

    console.log(`Found ${tokens.length} active tokens`);
    return tokens;
  } catch (error) {
    console.error("Error getting tokens:", error);
    return [];
  }
}

// Helper function to send notification to multiple tokens
async function sendNotification(message) {
  try {
    const response = await admin.messaging().sendEachForMulticast(message);

    console.log(`Successfully sent ${response.successCount} notifications`);

    if (response.failureCount > 0) {
      console.log(`Failed to send ${response.failureCount} notifications`);

      // Clean up invalid tokens
      const failedTokens = [];
      response.responses.forEach((resp, idx) => {
        if (!resp.success) {
          console.error(`Error sending to token ${idx}:`, resp.error);
          failedTokens.push(message.tokens[idx]);
        }
      });

      // Remove invalid tokens from database
      await cleanupInvalidTokens(failedTokens);
    }

    return response;
  } catch (error) {
    console.error("Error sending notification:", error);
    throw error;
  }
}

// Helper function to remove invalid tokens
async function cleanupInvalidTokens(invalidTokens) {
  try {
    const snapshot = await admin.database().ref("/fcm/tokens").once("value");
    const tokenData = snapshot.val();

    if (!tokenData) return;

    const updates = {};

    for (const deviceId in tokenData) {
      const device = tokenData[deviceId];
      if (invalidTokens.includes(device.token)) {
        updates[`/fcm/tokens/${deviceId}`] = null;
        console.log(`Removing invalid token for device ${deviceId}`);
      }
    }

    if (Object.keys(updates).length > 0) {
      await admin.database().ref().update(updates);
      console.log(`Cleaned up ${Object.keys(updates).length} invalid tokens`);
    }
  } catch (error) {
    console.error("Error cleaning up tokens:", error);
  }
}
