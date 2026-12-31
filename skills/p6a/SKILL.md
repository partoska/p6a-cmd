---
name: p6a
description: Construct p6a CLI commands and workflows for Partoska.com photo-sharing — install and login, list/create/update events, join events from an invite code or link, manage trusted guests of private events, give an event's photos a look (instant-film frame, date stamp, film or dashcam look, via a Partoska Shader script), upload and moderate media, review photos on the user's behalf (approve pending uploads against their rules, pick favorites, privacy-check before going public, find a moment), help hosts during a live event (coverage checks, guest nudges, live moderation), download photos in full quality, bulk sync, QR codes and share cards, diagnostic reports for Partoska support, shell scripts and cron jobs, and design event assets including collages and recap stories.
license: MIT
metadata:
  author: Partoska Laboratory
  version: "2.10.0"
---

# p6a CLI Skill

## Usage

- `/p6a` — describe what you want to do; the assistant will figure out the right command
- `/p6a sync my photos to ~/backup` — get the exact command to run
- `/p6a script to back up all my favorite events nightly` — get a shell script
- `/p6a create an event for Saturday's BBQ and give me the QR code` — create the event and download its QR
- `/p6a make a QR stand for event B-Day` — design an asset using event data
- `/p6a make a collage from the best photos of the BBQ` — download full-quality originals and design around them
- `/p6a download the favorite photos from Anna's wedding` — get the files into a local directory
- `/p6a give the wedding photos an instant-film look with our names` — write the look and turn it on safely
- `/p6a moderate the pending photos at the company party — nothing with drinks or logos` — review and approve uploads for you
- `/p6a favorite the 10 best photos from the BBQ` — review the photos and mark your picks
- `/p6a make the wedding public — check the photos first` — privacy-check before anyone with the link can see them
- `/p6a find the cake cutting photos from Ella's party` — search the photos for a moment
- `/p6a how are the photos going at the party? nudge the guests` — coverage check plus a reminder message
- `/p6a keep moderating the gala every 20 minutes until midnight` — live moderation on a schedule
- `/p6a make a recap story of the hike` — the event in order, a few captioned photos per moment
- `/p6a join the party from this invite: 6024 8910 2150 4542 9CCA B150 959F 1FEE` — join with a code from a printed card
- `/p6a let everyone from @firm.cz into the company party without waiting for approval` — trust a domain

## What This Skill Does

This skill makes you an expert on the `p6a` command-line tool for [Partoska.com](https://partoska.com) — a photo-sharing service for events. `p6a` runs anywhere a shell runs — interactive terminals, shell scripts, cron jobs, CI/CD pipelines — and covers authentication, event management, media upload/download/moderation, full-quality bulk sync, and sharing via invite links, QR codes, and printable cards. In an agent session you can also look at photos yourself and act for the user — moderating, curating, privacy-checking — and help a host keep a live event's photo collection going.

## Setup

`p6a` requires a one-time install and OAuth login. When the user asks how to install, download, update, verify, or log in — or a command fails with `p6a: command not found` or an auth error — read `references/install.md`; it covers npm and platform-specific installers, release-asset selection, checksums, the login flow, and troubleshooting. If the user's environment cannot install software, the task isn't possible with `p6a` in that environment — say so rather than improvising. Login needs no browser on the machine itself: the user approves it from any device.

Quick sanity check on an already-set-up machine:

```bash
p6a version   # binary installed and on PATH
p6a list      # credentials valid — prints accessible events
```

## Task Guides

Load the matching reference **before** starting any of these tasks:

| Task | Reference |
| --- | --- |
| Installing, updating, verifying, or logging in; `p6a: command not found` or auth errors | `references/install.md` |
| Looking at photos yourself and acting on them — moderating pending uploads, picking favorite photos or events, a privacy check before making an event public, finding a specific moment | `references/review.md` |
| Helping a host during a live event — how photo collection is going, gaps in coverage, nudging guests to upload, live moderation on a schedule | `references/hosting.md` |
| Designing an asset — QR stand, poster, ticket, invitation, HTML page, slide, collage, photo recap, recap story — or recommending a built-in share card | `references/design.md` |
| Giving an event's photos a look — an instant-film frame, a date stamp, a film, lomo or dashcam look — or writing, fixing or turning on its Partoska Shader script | `references/shader.md` |

When the user asks to make an event public, offer the privacy check from `references/review.md` before running `p6a update -p`.

---

## Command Reference

> **Windows note:** The shell examples below use Bash syntax. On Windows, use PowerShell or `.bat` equivalents unless you are running inside MSYS2, Git Bash, Cygwin, or WSL — in those environments the Bash examples work as-is.

### Authentication

```bash
p6a login                          # OAuth device flow — prints a link and code to approve on any device
p6a login -i config.ini            # Import credentials from an existing INI file
p6a login -F json                  # {"uri":…,"code":…,"expires":900}, then waits; exit code tells the outcome
p6a logout                         # Clear saved credentials
p6a status                         # Logged in? Exit code 0 (yes) or 1 (no)
p6a status -F json                 # {"login":true} or {"login":false}, same exit code
```

### List Events

```bash
p6a list                           # All accessible events (plain table)
p6a list -q "Birthday"             # Filter by name
p6a list -o                        # Only events you own
p6a list -f                        # Only favorited events
p6a list -c                        # Only events where you are a contributor
p6a list -F json                   # JSON output (pipe to jq)
p6a list -F csv                    # CSV output
p6a list -1                        # IDs only, one per line (pipe-friendly)
```

### Sync All Events

```bash
p6a sync -t ./photos               # Download all events into organized subdirs
p6a sync -t ~/backup -o            # Only events you own
p6a sync -t ~/backup -f            # Only favorited events
```

Sync creates one subdirectory per event, named `YYYY-MM-DD Event Name`, and skips files already downloaded. It is safe to run repeatedly. Events whose photos the user may not see (a private event they joined that the organizer hasn't let them into yet) are skipped with a warning; the rest still sync.

### Create & Update Events

```bash
p6a create -n "Summer BBQ"                              # New event, print table row
p6a create -n "Summer BBQ" -1                           # New event, print ID only

p6a update -e <event-id> -n "New Name"                 # Rename event
p6a update -e <event-id> -p                            # Make public
p6a update -e <event-id> -P                            # Make private
p6a update -e <event-id> -f                            # Mark as favorite
p6a update -e <event-id> -F                            # Unmark favorite
p6a update -e <event-id> -m                            # Enable upload moderation
p6a update -e <event-id> -M                            # Disable upload moderation
p6a update -e <event-id> -S 2025-06-01T12:00:00        # Set start date/time
p6a update -e <event-id> -E 2025-06-01T18:00:00        # Set end date/time
```

Dates use ISO 8601 format. Multiple update flags can be combined in one call.

### Join an Event

```bash
p6a join -i "6024 8910 2150 4542 9CCA B150 959F 1FEE"  # Printed code from a share card
p6a join -i https://partoska.com/i/<code>              # Invite link
p6a join -i <code-or-link> -1                          # Print the event ID only
p6a join -i <code-or-link> -F json                     # [{…}], the same event record as list/create
```

Use it when the user has an invite (a link, a QR code they decoded, or a code read off a printed card), not an event ID. The invite accepts UUIDs, grouped printed codes (optional `PARTOSKA.COM` prefix, OCR mistakes corrected), base64 codes, and `/i/`, `/q/` or `app.partoska.com` links. Joining again is harmless. In a private event, `"owner": false` and `"contributor": false` after joining mean the organizer still has to let the user in: until then the event's photos stay hidden from them too (`media` and `download` fail with HTTP 403, `sync` skips the event), so tell the user to wait for the organizer rather than retrying. In a public event every guest can see and upload photos. `list -F json` carries the same `contributor` field; `p6a list -c` lists only the events where the user is a contributor. A 404 means the invite is unknown or revoked, or the event is inactive.

### Trusted Guests (private events, admin only)

```bash
p6a trusted -e <event-id>                                  # Show the list
p6a trusted -e <event-id> -a @example.com -a anna@firm.cz  # Add entries
p6a trusted -e <event-id> -r anna@firm.cz                  # Remove an entry
p6a trusted -e <event-id> -c -a "a@x.cz, b@y.cz"           # Replace the whole list
p6a trusted -e <event-id> -c                               # Clear (everyone waits for approval)
p6a trusted -e <event-id> -F json                          # ["@example.com","anna@firm.cz"], also after a change
```

Guests whose email or exact domain (never subdomains) is on the list become contributors as soon as they join, without waiting for approval. Adding entries also approves at once the pending requests the list matches, so confirm with the user before adding a broad domain. Removing an entry does not revoke access already granted, and removing one that is not on the list is ignored. At most 200 entries. `-a` and `-r` change only the entries given, so a co-organizer's concurrent changes are kept; prefer them over `-c`, which empties the whole list.

p6a cannot approve one guest's access request directly, but the list can: when a guest is waiting, adding their email (`-a anna@firm.cz`) approves them at once. Taking the entry out again afterwards keeps their access, so do that only if the user wants the list to stay as it was. The list is only consulted for private events; in a public event every guest already has access.

### Photo Look (admin only)

```bash
p6a shader -e <event-id>                  # Show the look and how far rendering got
p6a shader -e <event-id> -1 > look.ts     # Save the current script to a file
p6a shader -e <event-id> -f look.ts       # Save a new script (checked first)
p6a shader -e <event-id> -f look.ts --on  # Save it and turn the look on
p6a shader -e <event-id> --off            # Show the plain photos again at once
```

The look is a Partoska Shader script — TypeScript against the `@partoska/p6a-shader` v1 API, not GLSL — that Partoska renders every JPEG photo of the event with. While it is on, guests see a photo only once the current script has rendered it (about 2 seconds a photo), so saving a new script over a look that is on hides the photos until they are rendered again: ask the user first. Read `references/shader.md` before writing a script or changing a look.

### Edit & Approve Media

```bash
# Favorite / unfavorite a media item
p6a edit -e <event-id> -m <media-id> -f    # mark as favorite
p6a edit -e <event-id> -m <media-id> -F    # unmark favorite

# Approve a media item in a moderated event (requires moderator permission)
p6a approve -e <event-id> -m <media-id>

# Revoke approval, putting the item back on hold (moderated events only)
p6a approve -e <event-id> -m <media-id> -r
```

### Download Media

```bash
# Download all media for an event
p6a download -e <event-id> -t ./photos

# Download only your own uploads
p6a download -e <event-id> -t ./photos -o

# Download only favorited media
p6a download -e <event-id> -t ./photos -f

# Download a single media item by ID
p6a download -e <event-id> -m <media-id> -t ./output.jpg

# Download screen-sized JPEGs instead of the originals
p6a download -e <event-id> -t ./photos -s preview
```

Files are named `IMG_0001.jpg`, `MOV_0001.mp4`, etc., sequentially from existing files. `-s` picks the size: `original` (default, full quality), `preview` (JPEG of 1920 px on the short side, for screens and slides; videos stay videos) or `thumbnail` (640 px JPEG).

### Upload a Photo

Upload a media file to an event. Prints the returned media UUID on success.

```bash
p6a upload -e <event-id> -s photo.jpg
```

On moderated events, uploaded media are created as unapproved and won't be visible to other guests until a moderator runs `p6a approve`.

### List Media in an Event

```bash
p6a media -e <event-id>            # Plain table
p6a media -e <event-id> -F json    # JSON (pipe to jq)
p6a media -e <event-id> -1         # IDs only
p6a media -e <event-id> -o         # Only your uploads
p6a media -e <event-id> -f         # Only favorited items
```

### Share an Event

```bash
p6a link -e <event-id>                           # Print invite URL to stdout
p6a qr -e <event-id>                             # Download QR code as <id>-qr.png
p6a qr -e <event-id> -t invite.png               # Download QR code to custom file
p6a qr -e <event-id> -F svg                      # SVG format instead of PNG
```

### Download a Share Card

Pre-built themed cards containing the event QR code, intended to prompt guests to upload photos. Not a general-purpose design tool — for custom assets see `references/design.md`.

```bash
p6a card -e <event-id> -d bday                   # Birthday/anniversary theme (PDF)
p6a card -e <event-id> -d tech                   # Corporate/conference theme (PDF)
p6a card -e <event-id> -d match                  # Sport/tournament theme (PDF)
p6a card -e <event-id> -d forest                 # Outdoor/nature theme (PDF)
p6a card -e <event-id> -d garden                 # Garden/floral theme (PDF)
p6a card -e <event-id> -d gold                   # Luxury/elegant theme (PDF)
p6a card -e <event-id> -d romantic               # Romantic/wedding theme (PDF)
p6a card -e <event-id> -d silver                 # Cool/modern elegant theme (PDF)
p6a card -e <event-id> -d neon                   # Party/nightlife theme (PDF)
p6a card -e <event-id> -d nineties               # Retro/1990s theme (PDF)
p6a card -e <event-id> -d cottage                # Cottage getaways, cabin weekends, countryside retreats (PDF)
p6a card -e <event-id> -d wish                   # Birthday balloons and confetti theme (PDF)
p6a card -e <event-id> -d velvet                 # Ballroom/gala theme (PDF)
p6a card -e <event-id> -d hallows                # Halloween haunted manor theme (PDF)

p6a card -e <event-id> -d bday -F jpg            # JPEG instead of PDF
p6a card -e <event-id> -d bday -t card.pdf       # Custom output file
p6a card -e <event-id> -d tech -b                # White background (no-background mode)
p6a card -e <event-id> -d forest -l cs -L business -p letter  # Czech, tiled layout
```

Supported card options are locale `en` (default), `cs`, `sk`, `pl`, `ru`, `es`, `de`, `fr`, `it`, `nl`, or `uk`, layout `single` (default) or `business`, and paper size `a4` (default) or `letter`. Downloading a share card requires organizer (admin) access.

### Diagnostic Report

```bash
p6a diag                           # Check the way to Partoska, send an anonymous report, print its reference
p6a diag -a                        # Send it with the account, so support can look at the user's events
p6a diag -n                        # Print the report (JSON) instead of sending it
p6a diag -1                        # Print the reference only, e.g. PK-3K9C4F
p6a diag -F json                   # {"reference":"PK-3K9C4F","level":"anonymous"}
```

Use it when a command keeps failing and the error does not say how to fix it: run `p6a diag` right after the failure (it reports the last failed command), then give the user the reference to quote to Partoska support. No login is needed. The plain output also summarizes the checks (Partoska reachable, clock, login, last error), which often explains the problem by itself. The report leaves out the login, the values given to the failed command and the home directory; it is anonymous unless the user agrees to `-a`. Offer `-n` first when the user wants to see what is sent, and when Partoska cannot be reached at all, so they can mail the report instead.

### Global Help and Configuration

| Invocation                       | Description                                                                 |
| -------------------------------- | --------------------------------------------------------------------------- |
| `-D, --dir <path>`               | Use a custom config directory on supported commands (default: `~/.p6a`)     |
| `p6a help`, `p6a -h`, `p6a --help` | Show top-level command help                                                |

---

## Common Workflows

### Workflow: Nightly Backup Script

```bash
#!/usr/bin/env bash
set -euo pipefail
p6a sync -t ~/backup
echo "Sync complete: $(date)"
```

Schedule with cron: `0 2 * * * /path/to/backup.sh`

### Workflow: Export Events to CSV

```bash
p6a list -F csv > events.csv
p6a list -q "Birthday" -F csv > birthday-events.csv   # filtered
```

### Workflow: Inspect Events with jq

```bash
# Pretty-print all events as JSON
p6a list -F json | jq .

# Extract just names and IDs
p6a list -F json | jq '.[] | {id: .id, name: .name}'

# Get IDs of all public events you own
p6a list -F json | jq -r '.[] | select(.public == true and .owner == true) | .id'

# Get IDs of moderated events (uploads need approval before becoming visible)
p6a list -F json | jq -r '.[] | select(.moderated == true) | .id'

# List unapproved media items for an event
p6a media -e <event-id> -F json | jq '.[] | select(.approved == false)'
```

### Workflow: Download Media from Multiple Events

```bash
p6a list -1 | xargs -I{} sh -c 'mkdir -p ./media/{} && p6a download -e {} -t ./media/{}'
```

### Workflow: Find and Download Media from an Event (PowerShell / Windows)

```powershell
# Find an event by name and download its media (no Bash required)
$eventId = p6a list -q "Birthday" -1 | Select-Object -First 1
p6a download -e $eventId -t .\photos
```

### Workflow: Upload Multiple Photos

```bash
EID=12cafe34-5b8a-4d2e-9f01-0203a4b5c6d7
for f in *.jpg; do
  p6a upload -e "$EID" -s "$f"
done
```

### Workflow: Approve All Pending Media in a Moderated Event

```bash
EID=12cafe34-5b8a-4d2e-9f01-0203a4b5c6d7
p6a media -e "$EID" -F json | \
  jq -r '.[] | select(.approved == false) | .id' | \
  xargs -I{} p6a approve -e "$EID" -m {}
```

This approves everything unseen. Use it only when the user explicitly wants that; when they ask you to *moderate*, *check*, or *review* the uploads, follow `references/review.md`.

### Workflow: Find and Share an Event

```bash
# Get event ID by name, then print QR and invite link
EVENT_ID=$(p6a list -q "Birthday" -1 | head -1)
p6a qr -e "$EVENT_ID" -t birthday-qr.png
p6a link -e "$EVENT_ID"
```

---

## Tips

- Use `-1` / `--format one` to get IDs suitable for shell scripting.
- `p6a sync` is idempotent — safe to run repeatedly without re-downloading.
- Event IDs are UUIDs (e.g., `12cafe34-5b8a-4d2e-9f01-0203a4b5c6d7`); use `p6a list -1` to retrieve them.
- Use `-D` to maintain separate credential profiles for different Partoska accounts.
