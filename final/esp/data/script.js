const compassSlider = document.getElementById('compassSlider');
const speedInput = document.getElementById('speed');
const speedError = document.getElementById('speedError');

if (compassSlider) {
	compassSlider.value = 0;
	updateCompass(0);
}

function updateCompass(pos) {
	document.getElementById('compassValue').innerText = `${pos}°`;
}

function sendCompassValue(pos) {
	fetch(`/compass?value=${pos}`);
}

function move(dir, dis) {
	fetch(`/${dir}${dis}`);
}

function find(dir) {
	fetch(`/find?dir=${dir}`);
}

function setSpeed() {
	const text = speedInput.value.trim();
	const speed = Number(text);

	if (text === '' || !Number.isInteger(speed) || speed < 20 || speed > 100) {
		speedError.innerText = '! Use a whole number 20-100';
		speedInput.classList.add('bad');
		return;
	}

	speedError.innerText = '';
	speedInput.classList.remove('bad');
	fetch(`/speed?value=${speed}`);
}

speedInput.addEventListener('keydown', (e) => {
	if (e.key === 'Enter') setSpeed();
});

// ERROR handling
setInterval(() => fetch('/ping').catch(() => {}), 1000);
