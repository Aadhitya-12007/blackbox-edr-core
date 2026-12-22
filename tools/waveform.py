"""Generate a self-contained SVG. Only validated numeric record data enters the markup."""

from math import ceil

from record import Record


def waveform(record: Record) -> str:
    peak = max(abs(value) for sample in record.samples for value in sample)
    limit = max(1, ceil(peak / 1000))

    def x(index):
        return 84 + 860 * index / (len(record.samples) - 1)

    def y(value_mg):
        return 244 - 146 * value_mg / (limit * 1000)

    svg = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 480" role="img">',
        f'<title>Record {record.sequence}, acceleration in g relative to impact</title>',
        '<rect width="1000" height="480" fill="#ffffff"/>',
        '<g font-family="system-ui, sans-serif" font-size="15" fill="#18354b">',
        f'<text x="40" y="42" font-size="23" font-weight="bold">Record {record.sequence}</text>',
        f'<text x="40" y="66">{len(record.samples)} samples at {record.rate_hz} Hz</text>',
        '<text x="42" y="85" fill="#586b7a">g</text>',
    ]
    for fraction in (-1, -0.5, 0, 0.5, 1):
        level = fraction * limit
        row = y(1000 * level)
        color = "#8ea0ab" if level == 0 else "#dce5eb"
        svg.append(f'<path d="M84 {row}h860" stroke="{color}"/>')
        svg.append(f'<text x="68" y="{row + 5}" text-anchor="end">{level:g}</text>')

    for i in [0, 25, 50, 75, record.trigger, 124, 149]:
        pos = x(i)
        color = "#a23629" if i == record.trigger else "#dce5eb"
        svg.append(f'<path d="M{pos:.2f} 98v292" stroke="{color}" stroke-dasharray="4 4"/>')
        svg.append(f'<text x="{pos:.2f}" y="417" text-anchor="middle">'
                   f'{record.time_ms(i):.4g}</text>')

    svg.append(f'<text x="{x(record.trigger):.2f}" y="87" fill="#a23629" '
               'text-anchor="middle" font-weight="bold">Trigger</text>')
    for axis, color in enumerate(("#1257b2", "#c14419", "#007e66")):
        points = " ".join(
            f"{x(i):.2f},{y(sample[axis]):.2f}" for i, sample in enumerate(record.samples)
        )
        svg.append(f'<polyline stroke="{color}" stroke-width="2" fill="none" points="{points}"/>')
        left = 730 + 80 * axis
        svg.append(f'<path d="M{left} 42h24" stroke="{color}" stroke-width="3"/>')
        svg.append(f'<text x="{left + 32}" y="47">{"XYZ"[axis]}</text>')
    svg.append('<text x="514" y="458" text-anchor="middle">Time from trigger (ms)</text>')
    svg.append("</g></svg>")
    return "\n".join(svg) + "\n"
