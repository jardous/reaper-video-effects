"""Translate a bounded prompt into LiveGrade controls or a Bloodshot recipe."""

import json
import re
import sys
from urllib.request import Request, urlopen

LOOKS = ("prism split", "kaleidoscope", "liquid glass", "vhs", "neon edges",
         "halftone", "thermal", "starburst")
OVERLAYS = ("embers", "snow", "rain", "bokeh", "aurora", "laser fan", "film burn", "hyperspace")
BLOODSHOT = ("warm", "cool", "lift", "contrast", "blur", "grain")
# Each tuple maps 0 to 100 percent onto a normalized CLAP interval.
SLIDERS = {"warm": (3, .5, 1), "cool": (3, .5, 0), "lift": (0, .5, 1),
           "contrast": (1, .5, 1), "saturation": (2, .5, 1), "vignette": (4, 0, 1),
           "effect mix": (19, 0, 1), "effect scale": (20, 0, 1), "motion speed": (21, 0, 1),
           "overlay mix": (23, 0, 1), "overlay scale": (24, 0, 1), "overlay speed": (25, 0, 1)}
ALIASES = {"film grain": "grain", "warm lighting": "warm", "floating embers": "embers",
           "vhs distortion": "vhs", "particles": "overlay mix", "lasers": "laser fan"}
RECIPES = {"80s rock concert": "vhs 40 + embers 70 + warm 30",
           "vintage film": "warm 35 + contrast 20 + grain 25",
           "neon concert": "neon edges 65 + laser fan 80"}


def translate(model, text):
    """Ask an explicitly selected local Ollama model for data, never executable code."""
    names = ", ".join((*LOOKS, *OVERLAYS, *SLIDERS, "grain", "blur"))
    rules = (f"Translate video requests into a command using only: {names}. "
             "Return JSON with one string field command. Example: vhs 40 + embers 70 + warm 30. "
             "Use numbers from 1 to 100. At most one creative effect and one overlay. "
             "Grain and blur can only combine with warm, cool, lift and contrast. "
             "For unsupported requests return an empty command.")
    body = json.dumps(dict(model=model, system=rules, prompt=text, stream=False, format="json")).encode()
    request = Request("http://127.0.0.1:11434/api/generate", body, {"Content-Type": "application/json"})
    with urlopen(request, timeout=30) as reply:
        command = json.loads(json.load(reply)["response"])["command"]
    if not isinstance(command, str) or not command:
        raise ValueError("The model could not translate that request")
    return command


def plan(text):
    """Validate the entire request before any host control or media item changes."""
    text = text.strip().lower()
    if not 0 < len(text) <= 500:
        raise ValueError("Enter 1 to 500 characters")
    mode = "auto"
    if text.startswith(("live:", "render:")):
        mode, text = text.split(":", 1)
        text = text.strip()
    if text.startswith("ollama:"):
        model, _, request = text[7:].partition(" ")
        if not request or not re.fullmatch(r"[\w./:-]+", model):
            raise ValueError("Use ollama:model-name followed by a request")
        text = translate(model, request).strip().lower()
    text = re.sub(r"^(?:make (?:it|this) look like (?:an? )?|add )", "", text)
    text = RECIPES.get(text, text)
    commands = []
    for part in re.split(r"\s*(?:\+|,|\band\b|\bwith\b)\s*", text):
        match = re.fullmatch(r"(?:(subtle|strong|less|more|no) )?([a-z][a-z ]*?)(?: (\d{1,3})%?)?", part)
        if not match:
            raise ValueError("Use commands like vhs 40 + embers 70 + warm 30")
        modifier, name, number = match.groups()
        name = ALIASES.get(name, name)
        if name not in (*LOOKS, *OVERLAYS, *SLIDERS, "grain", "blur"):
            raise ValueError(f"Unknown effect: {name}")
        if modifier and number:
            raise ValueError("Choose a modifier or a percentage")
        amount = int(number) if number else {"subtle": 25, "strong": 85, "no": 0,
                                            "less": 15, "more": 15}.get(modifier, 60)
        if amount > 100:
            raise ValueError("Maximum strength is 100")
        commands.append((name, amount, modifier))
    render = mode == "render" or (mode == "auto" and any(n in ("grain", "blur") for n, _, _ in commands))
    controls = {}
    summary = []
    recipe = []
    for name, amount, modifier in commands:
        relative = modifier in ("less", "more")
        summary.append(f"{modifier} {name}" if relative else f"{name} {amount}%")
        if render:
            if name not in BLOODSHOT or relative or not amount:
                raise ValueError("Bloodshot accepts warm, cool, lift, contrast, blur and grain at 1 to 100%. "
                                 "Apply live effects separately.")
            if name in recipe or (name in ("warm", "cool") and {"warm", "cool"}.intersection(recipe)):
                raise ValueError("Choose each setting once")
            recipe.extend((name, str(amount)))
            continue
        if name in LOOKS or name in OVERLAYS:
            menu, options = (18, LOOKS) if name in LOOKS else (22, OVERLAYS)
            if menu in controls:
                raise ValueError("Choose one creative effect and one overlay per instance")
            # Refinements must never replace a different active effect.
            controls[menu] = ("check" if relative or not amount else "set",
                              (options.index(name) + 1) / len(options))
            param, low, high = menu + 1, 0, 1
        elif name in SLIDERS:
            param, low, high = SLIDERS[name]
        else:
            raise ValueError(f"{name} requires Bloodshot rendering")
        if param in controls:
            raise ValueError("Choose each control once")
        value = (high - low) * amount / 100
        controls[param] = ("add", -value if modifier == "less" else value) if relative else ("set", low + value)
    lines = ["render" if render else "live", " + ".join(summary)]
    if render:
        lines.append(" ".join(recipe))
    else:
        lines.extend(f"{param} {op} {value:.8f}" for param, (op, value) in controls.items())
    return "\n".join(lines)


if __name__ == "__main__":
    try:
        print(plan(bytes.fromhex(sys.argv[1]).decode()))
    except Exception as error:
        print(f"event=prompt_error: {error}")
        sys.exit(1)
