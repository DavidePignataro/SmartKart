import React, { useState, useEffect } from 'react';
import axios from 'axios';
import './App.css';
import AdminPanel from './AdminPanel'; // Importa il nuovo componente

// ⚠️ URL API per LEGGERE i dati (già inserito)
const API_URL = "https://z5q2t3ivq9.execute-api.eu-north-1.amazonaws.com/V1/dati";

function App() {
  const [data, setData] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState(null);

  // Formattatore per la data
  const formatTimestamp = (timestamp) => {
    // I timestamp di DynamoDB sono in secondi, ma JS li vuole in millisecondi
    // Se il tuo timestamp è già in ms, togli il * 1000
    const date = new Date(timestamp * 1000); 
    return date.toLocaleString('it-IT', { 
      hour: '2-digit', 
      minute: '2-digit', 
      second: '2-digit', 
      day: '2-digit', 
      month: 'short' 
    });
  };

  useEffect(() => {
    const fetchData = async () => {
      try {
        setLoading(true);
        const response = await axios.get(API_URL);
        // Ordiniamo i dati dal più recente al più vecchio
        const sortedData = response.data.sort((a, b) => b.timestamp - a.timestamp);
        setData(sortedData);
        setError(null);
      } catch (err) {
        console.error("Errore nel recupero dati: ", err);
        setError(err.message);
      } finally {
        setLoading(false);
      }
    };

    fetchData();
  }, []);

  // --- Render dell'interfaccia ---

  if (loading) {
    return <div className="App-container"><h1>Caricamento dati... ⏳</h1></div>;
  }

  if (error) {
    return (
      <div className="App-container">
        <h1>🚨 Errore nel caricamento</h1>
        <p><strong>Dettaglio:</strong> {error}</p>
      </div>
    );
  }

  return (
    <div className="App-container">
      <header className="App-header">
        <h1>Dashboard Telemetria Kart 🏎️</h1>
      </header>
      
      {/* --- ECCO L'AGGIUNTA --- */}
      <AdminPanel />
      {/* ------------------------- */}
      
      <div className="data-list-container">
        <h2>Ultimi Rilevamenti</h2>
        {/* Mappiamo ogni "item" dei dati in una scheda (card) */}
        {data.map((item) => (
          <div key={item.timestamp} className="data-card">
            <h3>Pilota: <span>{item.pilot_id || 'N/D'}</span></h3>
            <p>Kart: <span>{item.device_id || 'N/D'}</span></p>
            <div className="data-grid">
              <div>
                <label>Velocità</label>
                <span>{item.velocita_kmh || 0} km/h</span>
              </div>
              <div>
                <label>G-Force X</label>
                <span>{item.g_force_x || 0} g</span>
              </div>
              <div>
                <label>Latitudine</label>
                <span>{item.latitudine || 0}</span>
              </div>
              <div>
                <label>Longitudine</label>
                <span>{item.longitudine || 0}</span>
              </div>
            </div>
            <div className="timestamp">
              {formatTimestamp(item.timestamp)}
            </div>
          </div>
        ))}
        {/* Se non ci sono dati */}
        {data.length === 0 && (
          <p>Nessun dato di telemetria trovato nel database.</p>
        )}
      </div>
    </div>
  );
}

export default App;