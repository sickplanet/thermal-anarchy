'use strict';

const form = document.getElementById('loginForm');
const result = document.getElementById('loginResult');
const button = document.getElementById('loginButton');

form.addEventListener('submit', async event => {
  event.preventDefault();
  const username = document.getElementById('username').value;
  const password = document.getElementById('password').value;
  if (username.includes(':')) {
    result.textContent = 'Username cannot contain a colon.';
    return;
  }
  button.disabled = true;
  result.textContent = '';
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 8000);
  try {
    const bytes = new TextEncoder().encode(username + ':' + password);
    const authorization = btoa(Array.from(bytes, byte => String.fromCharCode(byte)).join(''));
    const response = await fetch('/api/login', {
      method: 'POST',
      headers: {'Authorization': 'Basic ' + authorization, 'X-ThermalAnarchy-Request': '1'},
      cache: 'no-store',
      signal: controller.signal
    });
    const data = await response.json();
    if (!response.ok) throw new Error(data.error || `HTTP ${response.status}`);
    document.getElementById('password').value = '';
    window.location.replace('/');
  } catch (error) {
    result.textContent = error.name === 'AbortError' ? 'Gateway request timed out.' : error.message;
  } finally {
    clearTimeout(timer);
    button.disabled = false;
  }
});
