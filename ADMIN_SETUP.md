# Smart Laundry Admin Dashboard Update

## What's changed
- Adds an Admin dashboard navigation item for the verified account `dhiyaraj8501a@gmail.com`.
- Adds callable Cloud Function `getAdminDashboard`, which checks the authenticated, verified email on the server before returning reservation data.
- Shows all cloud reservations and machine status. It can display reports if documents exist in Firestore collection `machineReports`.

## Deploy
1. From `smart-laundry-dashboard/`, run `npm install`.
2. In `functions/`, run `npm install`.
3. Ensure Firebase Authentication Email/Password is enabled and the admin account email is verified.
4. Deploy the function: `firebase deploy --only functions:getAdminDashboard` (or deploy all functions).
5. Build and deploy the existing site: `npm run build` then `firebase deploy --only hosting`.

## Important
- This update does not create a failure-report submission form; it only displays existing `machineReports` documents if any.
- The current reservation creation function does not save `userName` or `roomNumber`, so those columns show a placeholder until the booking form and `createReservation` function are extended.
- Admin access is enforced in the callable function, not just hidden in the UI. Keep Firestore rules denying direct client reads/writes.
- The existing `.env` file may contain private configuration values. Do not share it publicly or commit it to a public repository.
- This change does not deploy anything to Firebase automatically.
