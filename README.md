# Automated Multi-Stock Algorithmic Trading Platform

**Discipline:** Software Engineering

A TypeScript web application for automating and monitoring multi-stock algorithmic trading workflows. It pairs a Vite frontend with a TypeScript server, Cloud Firestore persistence, and Gemini API integration.

## Overview

- **Multi-stock workflows:** Designed to manage and monitor automated trading activity across multiple stocks in one place.
- **Client and server:** Combines a `src` frontend built with Vite (`vite.config.ts`) and a TypeScript backend (`server.ts`).
- **Persistence and access rules:** Uses Firebase/Firestore configuration and security rules (`firebase-applet-config.json`, `firebase-blueprint.json`, `firestore.rules`).
- **AI integration:** Configured to connect to the Gemini API via `GEMINI_API_KEY`.

## Stack

- **Language:** TypeScript
- **Frontend:** Vite (`index.html`, `src`, `vite.config.ts`)
- **Backend:** TypeScript (`server.ts`)
- **Database & Rules:** Firebase / Cloud Firestore (`firestore.rules`, `firebase-applet-config.json`, `firebase-blueprint.json`)
- **Tooling:** Node.js / Bun (`package.json`, `bun.lock`)

## Running locally

**Prerequisites:** Node.js (or Bun)

1. Install dependencies:
   ```bash
   npm install
   ```
   *(Or `bun install` if using Bun.)*

2. Copy `.env.example` to `.env.local` and set `GEMINI_API_KEY` to your Gemini API key (along with any other variables listed in `.env.example`).

3. Start the app:
   ```bash
   npm run dev
   ```
