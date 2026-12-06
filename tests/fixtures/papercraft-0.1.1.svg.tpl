<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512">
  <title>C200 Studio</title>
  <desc>A webcam with a wide body, a round lens, and a monitor clip.</desc>
  <defs>
    <linearGradient id="body" x1="0" y1="0" x2="1" y2="1">
      <stop stop-color="{{ icon_main }}"/>
      <stop offset="1" stop-color="{{ icon_main_end }}"/>
    </linearGradient>
    <rect id="case" x="49" y="125" width="414" height="225" rx="90"/>
    <path id="clip" d="M208 331h96v57l49 20v26H159v-26l49-20z"/>
  </defs>
  <g fill="{{ icon_shadow }}" transform="translate(0 14)">
    <use href="#clip"/>
    <use href="#case"/>
  </g>
  <use href="#clip" fill="{{ icon_paper }}"/>
  <use href="#case" fill="url(#body)"/>
  <circle cx="256" cy="237" r="78" fill="{{ icon_paper }}"/>
  <circle cx="256" cy="237" r="60" fill="{{ icon_shadow }}"/>
  <circle cx="256" cy="237" r="36" fill="{{ icon_main_end }}"/>
  <circle cx="243" cy="224" r="12" fill="{{ icon_paper }}"/>
  <circle cx="388" cy="237" r="12" fill="{{ icon_paper }}"/>
</svg>
