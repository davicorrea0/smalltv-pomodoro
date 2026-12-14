(function () {
  var sec = document.getElementById("dia");
  if (!sec) return;
  var palco = sec.querySelector(".pd-dia-palco");
  var items = [].slice.call(sec.querySelectorAll(".pd-dia-item"));
  var segs = [].slice.call(sec.querySelectorAll(".pd-dia-seg"));
  var imgs = [].slice.call(sec.querySelectorAll(".pd-dia-dev .screen img"));
  var horaEl = document.getElementById("dia-hora");
  var tagEl = document.getElementById("dia-tag");
  var idxEl = document.getElementById("dia-idx");
  if (!palco || !items.length) return;

  var cur = 0;
  var timer = null;
  var vis = false;
  var hovering = false;
  var reduce = window.matchMedia && window.matchMedia("(prefers-reduced-motion: reduce)").matches;

  function go(i) {
    i = (i + items.length) % items.length;
    cur = i;
    var btn = items[i];
    var fase = btn.getAttribute("data-fase") || "manha";
    palco.setAttribute("data-fase", fase);
    if (horaEl) horaEl.textContent = btn.getAttribute("data-hora") || "";
    if (tagEl) tagEl.textContent = btn.getAttribute("data-tag") || "";
    if (idxEl) idxEl.textContent = "0" + (i + 1) + " / 0" + items.length;
    items.forEach(function (el, k) {
      el.classList.toggle("on", k === i);
      el.setAttribute("aria-pressed", k === i ? "true" : "false");
    });
    segs.forEach(function (el, k) {
      el.classList.toggle("on", k === i);
      el.setAttribute("aria-selected", k === i ? "true" : "false");
    });
    imgs.forEach(function (img, k) {
      img.classList.toggle("on", k === i);
    });
  }

  function stop() {
    if (timer) { clearInterval(timer); timer = null; }
  }

  function start(delay) {
    stop();
    if (reduce || !vis || hovering) return;
    timer = setInterval(function () { go(cur + 1); }, delay || 4500);
  }

  items.forEach(function (el, i) {
    el.addEventListener("click", function () { go(i); start(6000); });
    el.addEventListener("keydown", function (e) {
      if (e.key === "ArrowDown" || e.key === "ArrowRight") {
        e.preventDefault();
        var n = (i + 1) % items.length;
        go(n); items[n].focus(); start(6000);
      } else if (e.key === "ArrowUp" || e.key === "ArrowLeft") {
        e.preventDefault();
        var p = (i - 1 + items.length) % items.length;
        go(p); items[p].focus(); start(6000);
      }
    });
  });

  segs.forEach(function (el, i) {
    el.addEventListener("click", function () { go(i); start(6000); });
  });

  sec.addEventListener("mouseenter", function () { hovering = true; stop(); });
  sec.addEventListener("mouseleave", function () { hovering = false; start(4500); });

  if ("IntersectionObserver" in window) {
    new IntersectionObserver(function (entries) {
      vis = entries.some(function (e) { return e.isIntersecting; });
      if (vis) start(4500); else stop();
    }, { threshold: 0.25 }).observe(sec);
  } else {
    vis = true;
    start(4500);
  }
})();
