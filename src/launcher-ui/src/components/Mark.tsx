// The logo: a door frame, cut open by one diagonal line. The paths match
// assets/icon; the colours come from the stylesheet.
// "standing" crops the line at the foot of the frame, for a mark on a floor.
export function Mark({ className = "mark", standing = false }: { className?: string; standing?: boolean }) {
  return (
    <svg className={className} viewBox={standing ? "116 54 336 374" : "116 54 336 404"}
      preserveAspectRatio={standing ? "xMaxYMax meet" : undefined} aria-hidden="true" focusable="false">
      <path className="mark-frame" d="M122 404V78H370L331 130H174V336Z M338 250L390 182V428H338Z" />
      <path className="mark-line" d="M416 60L446 78L152 452L122 434Z" />
    </svg>
  );
}
