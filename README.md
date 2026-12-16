# Smart Dine

A restaurant discovery and table-reservation website with a backend written entirely in C. No database is used.

## Features
- Search restaurants by name, location or cuisine
- Restaurant details and opening hours
- Date, guest-count and time-slot selection
- Server-side table availability checks
- Prevents overlapping bookings for the same table
- View reservations using the booking phone number
- Cancel confirmed reservations
- Responsive mobile-friendly interface

## Deploy to Render
1. Extract this ZIP.
2. Upload all extracted files and folders to a new GitHub repository (keep `Dockerfile` at repository root).
3. In Render, choose **New + → Web Service**, connect the repository, and select Docker runtime.
4. Deploy. Render uses the included Dockerfile and `PORT` environment variable.

## Important: no database / in-memory data
Restaurant and table data are defined in `server.c`. Bookings are stored in C arrays in RAM. They work while the server process stays alive, but all bookings reset whenever Render restarts or redeploys the service. This is intentional to meet the no-database requirement. Do not use this version for real customer bookings where durable records are required.

## Local build (optional)
Requires GCC:
```sh
gcc -std=gnu11 -O2 server.c -o smartdine
PORT=8080 ./smartdine
```
Then open http://localhost:8080.
