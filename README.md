# freshfold — Smart Laundry dashboard

A responsive React + Vite dashboard for the Smart Laundry prototype. Includes overview, reservation form, booking list, machine QR display, OTP entry, Firebase Authentication, and Cloud Functions source.

## 1) Run the dashboard locally (demo mode)

1. Install Node.js LTS from https://nodejs.org/ if it is not installed.
2. Extract this folder and open it in VS Code.
3. Open Terminal in this folder and run:

   ```bash
   npm install
   npm run dev
   ```

4. Open the local URL printed by Vite (usually `http://localhost:5173`).
5. In demo mode, reservations are saved only in that browser's local storage. Demo OTPs are not secure and are not connected to the ESP32.

## 2) Connect Firebase for cloud reservations

1. In Firebase Console, create/open your project: https://console.firebase.google.com/
2. Add a Web App under Project settings and copy its config values.
3. Enable **Authentication → Email/Password**.
4. Create a **Cloud Firestore** database.
5. Copy `.env.example` to a file named `.env`, then fill in the web app's config values:

   ```env
   VITE_FIREBASE_API_KEY=...
   VITE_FIREBASE_AUTH_DOMAIN=your-project.firebaseapp.com
   VITE_FIREBASE_PROJECT_ID=your-project-id
   VITE_FIREBASE_APP_ID=...
   VITE_FIREBASE_MESSAGING_SENDER_ID=...
   ```

6. Restart Vite after changing `.env` (`Ctrl+C`, then `npm run dev`). Sign in or create a user account in the dashboard.

## 3) Deploy server-side OTP verification

A secure OTP must be generated and checked by the backend, not only in browser code. The `functions/` folder includes callable Cloud Functions for creating conflict-checked reservations, listing the signed-in user's bookings, and verifying a single-use OTP.

1. Install the Firebase CLI: `npm install -g firebase-tools`
2. Sign in: `firebase login`
3. In this folder, select your Firebase project: `firebase use --add`
4. Install function dependencies: `cd functions && npm install && cd ..`
5. Set a long random secret for OTP hashing: `firebase functions:secrets:set OTP_PEPPER`
6. Deploy functions and Firestore rules: `firebase deploy --only functions,firestore:rules`

Cloud Functions deployment may require the Firebase/Google Cloud billing plan. Check the current Firebase pricing before enabling billing.

## Important hardware integration note

This starter does **not yet connect the dashboard's cloud unlock request to the ESP32**. OTP verification writes a cloud-side unlock request to `machines/machine-01`; the ESP32 must securely listen for or poll that request, confirm it is fresh, and actuate the servo. The vibration sensor also still reports only locally until ESP32 cloud telemetry is added. Do not treat the web UI/demo mode as a production access-control system.

For the current local prototype, the machine QR on the verification screen can be tested with the **Use demo scan** button. A printed QR should use the deployed HTTPS URL once Firebase Hosting has been deployed; a `localhost` QR will not open on a different phone.
