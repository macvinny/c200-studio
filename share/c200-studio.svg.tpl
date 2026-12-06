<svg xmlns="http://www.w3.org/2000/svg" width="512" height="512" viewBox="0 0 512 512">
  <title>C200 Studio</title>
  <desc>The Anker PowerConf C200 from the front, with its round lens and status light.</desc>
  <defs>
    <linearGradient id="body" x2="1" y2="1">
      <stop stop-color="{{ icon_main_end }}"/>
      <stop offset="1" stop-color="{{ icon_main }}"/>
    </linearGradient>
    <rect id="case" x="119" y="67" width="274" height="284" rx="87"/>
  </defs>
  <g transform="translate(256 250) scale(1.16) translate(-256 -209)">
    <use href="#case" fill="{{ icon_shadow }}" transform="translate(0 12)"/>
    <use href="#case" fill="url(#body)"/>
    <rect x="151" y="97" width="210" height="200" rx="62" fill="{{ icon_shadow }}"/>
    <circle cx="256" cy="198" r="65" fill="{{ icon_paper }}"/>
    <circle cx="256" cy="198" r="54" fill="{{ icon_shadow }}"/>
    <circle cx="256" cy="198" r="29" fill="{{ icon_main_end }}"/>
    <circle cx="256" cy="323" r="10" fill="{{ icon_paper }}"/>
  </g>
</svg>
