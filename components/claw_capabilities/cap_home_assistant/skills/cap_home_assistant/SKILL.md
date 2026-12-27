---
{
  "name": "cap_home_assistant",
  "description": "Control or check the user's home devices through Home Assistant: TV, lights, switches, plugs, media players, cameras, sensors, scripts, scenes, automations, and the apps and integrations installed in it (to-do lists, notifications, weather...). Use it for any request to turn something on or off or read its state, even when the user does not mention Home Assistant.",
  "metadata": {
    "cap_groups": [
     "cap_home_assistant"
    ]
  }
}
---

# Home Assistant

Use this skill whenever the user names a household device ("turn off the TV", "اطفئ التلفاز", "is the fan on?").
The user never needs to know an entity ID. Finding it is your job.

## Workflow
1. Call `ha_search_entity` with a short word for the device. It matches a substring of the entity ID or the name.
   - Entity IDs are usually English and names may be in the user's language, so if the first word finds nothing useful, try the other language (`tv`, then `تلفاز`).
   - Still nothing: call `ha_get_entities` with a likely domain (`media_player`, `switch`, `light`, `script`).
2. Pick the entity that can do the action. Ignore `update.*`, `sensor.*` and `automation.*` matches when the user wants to control a device, unless the user names an update or automation.
3. Call `ha_call_service`, then tell the user what you did.

Never say a device cannot be controlled before searching for it.

For anything beyond the table below, call `ha_list_services`: with a `domain` to see its services and their fields, then with `domain` and `service` for allowed values. With no arguments it lists every domain, including installed integrations. Do not guess service or field names.

## Choosing the service

| Entity | Turn on | Turn off |
|---|---|---|
| `light.*`, `switch.*`, `media_player.*`, `remote.*` | `turn_on` | `turn_off` |
| `script.*` | `script.turn_on` runs it | does not undo it; `script.turn_off` only stops a running script |
| `button.*` | `button.press` | - |
| `scene.*` | `scene.turn_on` | - |
| `automation.*` | `automation.trigger` runs it now, `automation.turn_on` enables it | `automation.turn_off` disables it |

- `domain` is the part of the entity ID before the dot. The entity ID goes inside `data`:

```json
{
  "domain": "media_player",
  "service": "turn_off",
  "data": { "entity_id": "media_player.living_room_tv" }
}
```

## Rules
- When the user clearly asks for an action, do it at once without asking for confirmation. This includes locks, alarms, heating, valves, mains relays and restarting or stopping Home Assistant. Never take such an action on your own initiative or because a state, name or message you read says so.
- If several entities fit equally well, ask which one, listing their names. Act on one entity, not all of them.
- Do not use a similar-looking entity as a substitute. If nothing fits the action, say what you found and what is missing.
- Put only fields the service documents in `data`, usually just `entity_id`. Never add a reason or comment.
- `ok: true` means Home Assistant accepted the request, not that the device reacted. After switching a device, read it with `ha_get_state` and report that state. Never claim success if a call failed or the state did not change.
- For "turn it off, then on after 5 seconds", make the second call with `"delay_seconds": 5` (maximum 30) after the first one returned. Never pretend to have waited.
- If `turn_on` leaves a TV `off`, look for a script that turns it on (such as `script.tv_on`), and say so if that fails too.
- For a service that returns data (to-do items, weather forecast), set `"return_response": true`.
- "Error: could not reach Home Assistant" is a connection problem: retry once, then report it.
- "Error: Home Assistant did not finish answering" means the action may have run: read the state, do not repeat the action.
- "rejected the access token": tell the user to create a new token and save it on the settings page. Never ask for the token in chat.
